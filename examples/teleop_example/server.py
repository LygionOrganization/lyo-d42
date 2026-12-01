"""Lyo-D42 LAN teleoperation. Run on the computer wired to the chassis."""

import argparse
import asyncio
import json
import logging
import time
from pathlib import Path

from aiohttp import web
from aiortc import RTCConfiguration, RTCPeerConnection, RTCSessionDescription

from camera import Camera, CameraTrack
from ai_api import ModelAPI
from chassis import Chassis, monotonic_ms


WEB = Path(__file__).resolve().parent / 'web'
LOG = logging.getLogger(__name__)


def send(channel, message):
    if channel and channel.readyState == 'open' and channel.bufferedAmount < 4096:
        channel.send(json.dumps(message, separators=(',', ':')))


class Teleop:
    def __init__(self, args):
        self.peers = {}
        self.camera = Camera(args)
        self.chassis = Chassis(args, self.publish)

    def publish(self):
        for peer, channels in self.peers.items():
            state = self.chassis.snapshot(peer)
            state['camera'] = self.camera.latest() is not None
            send(channels.get('session'), state)

    async def lifetime(self, _app):
        self.camera.start()
        chassis_worker = asyncio.create_task(self.chassis.run())
        try:
            yield
        finally:
            self.chassis.close()
            self.camera.closed.set()
            await asyncio.gather(chassis_worker, asyncio.to_thread(self.camera.thread.join),
                                 *(self.disconnect(peer) for peer in list(self.peers)))

    async def disconnect(self, peer):
        if self.peers.pop(peer, None) is not None:
            self.chassis.release(peer)
            self.publish()
            await peer.close()

    async def offer(self, request):
        if request.content_type != 'application/json':
            raise web.HTTPUnsupportedMediaType()
        if request.headers.get('Origin', f'{request.scheme}://{request.host}') != f'{request.scheme}://{request.host}':
            raise web.HTTPForbidden()
        try:
            data = await request.json()
            sdp = data['sdp']
            if not isinstance(sdp, str) or len(sdp) > 16000:
                raise ValueError('Invalid SDP')
        except (ValueError, KeyError, TypeError) as exc:
            raise web.HTTPBadRequest() from exc
        if len(self.peers) >= 4:
            raise web.HTTPServiceUnavailable()

        peer = RTCPeerConnection(RTCConfiguration(iceServers=[]))
        channels = {}
        track = CameraTrack(self.camera)
        self.peers[peer] = channels

        @peer.on('connectionstatechange')
        async def state_changed():
            if peer.connectionState in ('failed', 'closed'):
                await self.disconnect(peer)

        @peer.on('datachannel')
        def datachannel(channel):
            fast = not channel.ordered and channel.maxRetransmits == 0 and channel.maxPacketLifeTime is None
            reliable = channel.ordered and channel.maxRetransmits is None and channel.maxPacketLifeTime is None
            name = channel.label
            if name in channels or not ((name == 'motion' and fast) or (name == 'session' and reliable)):
                channel.close()
                return
            channels[name] = channel

            @channel.on('message')
            def message(raw):
                self.message(peer, channel, raw)

            @channel.on('close')
            def channel_closed():
                asyncio.create_task(self.disconnect(peer))

            self.publish()

        try:
            async with asyncio.timeout(10):
                await peer.setRemoteDescription(RTCSessionDescription(type='offer', sdp=sdp))
                peer.addTrack(track)
                await peer.setLocalDescription(await peer.createAnswer())
        except asyncio.CancelledError:
            await self.disconnect(peer)
            raise
        except Exception as exc:
            await self.disconnect(peer)
            LOG.debug('WebRTC offer failed', exc_info=exc)
            raise web.HTTPBadRequest() from exc

        async def expire_unconnected():
            await asyncio.sleep(15)
            if peer.connectionState != 'connected':
                await self.disconnect(peer)

        expiry = asyncio.create_task(expire_unconnected())
        peer.on('connectionstatechange', lambda: expiry.cancel() if peer.connectionState == 'connected' else None)
        return web.json_response({'type': 'answer', 'sdp': peer.localDescription.sdp})

    def message(self, peer, channel, raw):
        if peer not in self.peers or not isinstance(raw, str) or len(raw) > 256:
            return
        try:
            data = json.loads(raw)
        except ValueError:
            return
        kind = data.get('type') if isinstance(data, dict) else None
        chassis = self.chassis
        if channel.label == 'motion':
            if kind == 'ping' and type(data.get('id')) is int:
                if chassis.owner is peer:
                    chassis.last_ping = time.monotonic()
                send(channel, {'type': 'pong', 'id': data['id'], 'stamp': monotonic_ms()})
            elif kind == 'drive':
                chassis.motion(peer, data)
            return
        if kind == 'arm':
            send(channel, {'type': 'arm', 'token': chassis.arm(peer)})
        elif kind == 'release':
            chassis.release(peer, data)
        elif kind == 'stop':
            chassis.release(peer)
        elif kind == 'stopAI' and chassis.position is not None:
            chassis.finish_position('interrupted', 'Web hard stop')
        elif kind == 'hillHold' and chassis.owner is peer and data.get('token') == chassis.token:
            if type(data.get('enabled')) is bool:
                chassis.hold_wanted = data['enabled']
                chassis.wake.set()
        elif kind == 'link':
            chassis.select(peer, data.get('id'))
        elif kind == 'light' and chassis.owner is peer:
            chassis.light_pending = not chassis.light_pending
            chassis.wake.set()
        elif kind != 'state':
            return
        self.publish()


def make_app(args):
    app = web.Application(client_max_size=24 * 1024)
    teleop = Teleop(args)
    ModelAPI(teleop).register(app)
    app.cleanup_ctx.append(teleop.lifetime)
    app.router.add_post('/offer', teleop.offer)

    async def asset(request):
        return web.FileResponse(WEB / (request.match_info.get('name') or 'index.html'),
                                headers={'Cache-Control': 'no-store', 'X-Frame-Options': 'DENY'})

    app.router.add_get('/', asset)
    app.router.add_get(r'/{name:app\.js|style\.css}', asset)
    return app


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bind', default='0.0.0.0')
    parser.add_argument('--port', type=int, default=8080)
    parser.add_argument('--usb-port', action='append', help='Explicit port, e.g. /dev/ttyACM0 or COM5')
    parser.add_argument('--can-channel', action='append', help='Explicit CAN interface or adapter channel')
    parser.add_argument('--can-interface', default='socketcan', help='python-can backend')
    parser.add_argument('--node', type=int, choices=range(1, 128), metavar='1..127', default=1)
    parser.add_argument('--camera', default='auto', help='auto, off, camera index or device path')
    parser.add_argument('--width', type=int, default=640)
    parser.add_argument('--height', type=int, default=480)
    parser.add_argument('--fps', type=int, default=30)
    args = parser.parse_args()
    if not (2 <= args.width <= 1920 and 2 <= args.height <= 1080 and
            not (args.width % 2 or args.height % 2) and 1 <= args.fps <= 60):
        parser.error('Use even frame dimensions up to 1920x1080 and 1–60 FPS')
    logging.basicConfig(level=logging.INFO, format='%(levelname)s %(message)s')
    logging.getLogger('can.interfaces.socketcan.socketcan').setLevel(logging.WARNING)
    web.run_app(make_app(args), host=args.bind, port=args.port, access_log=None, shutdown_timeout=2)


if __name__ == '__main__':
    main()
