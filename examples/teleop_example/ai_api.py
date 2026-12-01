"""Latest camera image and single-action control for LAN model clients."""

import asyncio
import json
import time

import cv2
from aiohttp import WSMsgType, web

from chassis import AI_PING_TIMEOUT, PositionAction


def number(value, low, high, name):
    if type(value) not in (int, float) or not low <= value <= high:
        raise ValueError(f'{name} must be a number in [{low}, {high}]')
    return value


def parse_action(data, max_speed):
    method = data.get('op')
    if method not in ('move', 'turn'):
        raise ValueError('Expected move or turn')
    key, low, high, unit = (('distance_m', -32.768, 32.767, .001) if method == 'move' else
                            ('degrees', -327.68, 327.67, .01))
    if set(data) - {'op', key, 'speed_mps', 'accel_mps2', 'timeout_s'}:
        raise ValueError('Unexpected action field')
    target = number(data.get(key), low, high, key)
    if abs(target) < unit:
        raise ValueError(f'Absolute {key} must be at least {unit}')
    speed = number(data.get('speed_mps', min(.05, max_speed)), .005, max_speed, 'speed_mps')
    accel = number(data.get('accel_mps2', .2), .01, 2.54, 'accel_mps2')
    timeout = number(data.get('timeout_s', 30), .1, 120, 'timeout_s')
    return PositionAction(method, target, speed, accel, time.monotonic() + timeout)


class ModelAPI:
    def __init__(self, teleop):
        self.camera, self.chassis = teleop.camera, teleop.chassis
        self.encode_lock = asyncio.Lock()
        self.cached_stamp = self.jpeg = None

    async def status(self, request):
        snapshot = self.chassis.snapshot(None)
        return web.json_response({
            'transport': snapshot['active'], 'ready': snapshot['ready'],
            'owner': 'ai' if self.chassis.position else 'web' if self.chassis.owner is not None else None,
            'camera': self.camera.latest() is not None, 'voltage': snapshot['voltage'],
            'tilt': snapshot['tilt'], 'chassis_state': self.chassis.status.get('state'),
            'wheels': self.chassis.status.get('wheels', []),
        }, headers={'Cache-Control': 'no-store'})

    async def latest_jpeg(self):
        async with self.encode_lock:
            stamp, frame = self.camera.sample
            if frame is None or time.monotonic() - stamp >= 1:
                raise web.HTTPServiceUnavailable(text='No fresh camera frame')
            if self.cached_stamp != stamp:
                ok, encoded = await asyncio.to_thread(cv2.imencode, '.jpg', frame, [cv2.IMWRITE_JPEG_QUALITY, 82])
                if not ok:
                    raise web.HTTPServiceUnavailable()
                self.jpeg, self.cached_stamp = encoded.tobytes(), stamp
            return stamp, self.jpeg

    async def frame(self, request):
        stamp, jpeg = await self.latest_jpeg()
        return web.Response(body=jpeg, content_type='image/jpeg', headers={
            'Cache-Control': 'no-store', 'X-Frame-Monotonic-Ms': str(int(stamp * 1000))})

    async def stream(self, request):
        stamp, jpeg = await self.latest_jpeg()
        response = web.StreamResponse(headers={
            'Content-Type': 'multipart/x-mixed-replace; boundary=frame', 'Cache-Control': 'no-store'})
        await response.prepare(request)
        previous = None
        try:
            while not self.camera.closed.is_set():
                if stamp != previous:
                    header = f'--frame\r\nContent-Type: image/jpeg\r\nContent-Length: {len(jpeg)}\r\n\r\n'
                    await response.write(header.encode() + jpeg + b'\r\n')
                    previous = stamp
                await asyncio.sleep(.1)
                stamp, jpeg = await self.latest_jpeg()
        except (ConnectionError, web.HTTPServiceUnavailable):
            pass
        return response

    @staticmethod
    def check_origin(request):
        origin = request.headers.get('Origin')
        if origin is not None and origin != f'{request.scheme}://{request.host}':
            raise web.HTTPForbidden()

    async def stop(self, request):
        self.check_origin(request)
        if request.content_type != 'application/json':
            raise web.HTTPUnsupportedMediaType()
        try:
            data = await request.json()
        except ValueError as exc:
            raise web.HTTPBadRequest(text='Expected {}') from exc
        if data != {}:
            raise web.HTTPBadRequest(text='Expected {}')
        if self.chassis.position is None:
            return web.json_response({'state': 'no_ai_action'})
        self.chassis.finish_position('interrupted', 'AI stop requested')
        return web.json_response({'state': 'stop_requested'})

    async def control(self, request):
        self.check_origin(request)
        ws = web.WebSocketResponse(max_msg_size=1024)
        await ws.prepare(request)
        action = None
        chassis = self.chassis
        try:
            while True:
                message = await ws.receive(timeout=2 if action else 10)
                if message.type != WSMsgType.TEXT:
                    break
                data = json.loads(message.data)
                if not isinstance(data, dict):
                    raise ValueError('Expected a JSON object')
                if action is None:
                    action = parse_action(data, min(.5, chassis.status.get('max_speed', .5)))
                    wheels = chassis.status.get('wheels', [])
                    if not chassis.ready() or len(wheels) != 2 or not all(w.get('valid') for w in wheels):
                        await ws.send_json({'state': 'unavailable'})
                        break
                    if not chassis.begin_position(ws, action):
                        await ws.send_json({'state': 'busy'})
                        break
                elif data == {'op': 'stop'}:
                    if chassis.position is action:
                        chassis.finish_position('interrupted', 'Client requested stop')
                elif data == {'op': 'ping'}:
                    now = time.monotonic()
                    if chassis.position is action:
                        if now - chassis.last_ping >= AI_PING_TIMEOUT or now >= action.expires:
                            chassis.finish_position('interrupted', 'Action deadline or client heartbeat expired')
                        else:
                            chassis.last_ping = now
                else:
                    raise ValueError('One action per connection. Expected ping or stop')
                await ws.send_json({'state': action.state, 'detail': action.detail})
                if action.state not in ('queued', 'running'):
                    break
        except ValueError as exc:
            await ws.send_json({'state': 'invalid', 'detail': str(exc)})
        except (TimeoutError, ConnectionError):
            pass
        finally:
            if chassis.owner is ws:
                chassis.finish_position('interrupted', 'Control connection closed')
            await ws.close()
        return ws

    def register(self, app):
        app.router.add_get('/api/ai/status', self.status)
        app.router.add_get('/api/ai/frame.jpg', self.frame)
        app.router.add_get('/api/ai/stream.mjpg', self.stream)
        app.router.add_get('/api/ai/control', self.control)
        app.router.add_post('/api/ai/stop', self.stop)
