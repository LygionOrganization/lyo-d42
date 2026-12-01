"""Single-owner wired control. All chassis I/O is serialized by run()."""

import asyncio
import errno
import logging
import math
import secrets
import socket
import threading
import time
from dataclasses import dataclass
from pathlib import Path

import can
from serial.tools.list_ports import comports

from lyo_d42 import TRACK, CanReplyTimeout, CanTransport, Client, DeviceError, SerialTransport, can_encode


LOG = logging.getLogger(__name__)
IO_ERRORS = (OSError, DeviceError, can.CanError)
INPUT_TIMEOUT = .220
PACKET_AGE_MS = 350
AI_PING_TIMEOUT = .75


@dataclass
class PositionAction:
    method: str
    target: float
    speed: float
    acceleration: float
    expires: float
    state: str = 'queued'
    detail: str = ''
    poll_at: float = 0
    heartbeat_at: float = 0


def monotonic_ms():
    return int(time.monotonic() * 1000)


class StopRequested(Exception):
    """Leave a pending reply wait so the I/O worker can transmit T800."""


class BoundedCan(CanTransport):
    def __init__(self, bus, node):
        super().__init__(bus, node)
        self.interrupt = threading.Event()

    def send(self, command):
        if command['T'] in (804, 805, 806, 810) and self.interrupt.is_set():
            raise StopRequested()
        identifier, data = can_encode(command, self.node)
        self.bus.send(can.Message(arbitration_id=identifier, is_extended_id=False, data=data), timeout=.025)

    def _receive(self, timeout):
        end = time.monotonic() + timeout
        while not self.interrupt.is_set():
            remaining = end - time.monotonic()
            if remaining <= 0:
                return None
            frame = self.bus.recv(min(.008, remaining))
            if frame is not None:
                return frame
        raise StopRequested()


def candidates(args):
    # USB CDC on ESP32-S3 uses Espressif's VID. Explicit ports support custom IDs.
    usb = args.usb_port or [p.device for p in comports() if p.vid == 0x303A]
    channels = args.can_channel
    if not channels and args.can_interface == 'socketcan' and hasattr(socket, 'AF_CAN'):
        channels = []
        for path in Path('/sys/class/net').glob('*/type'):
            try:
                if path.read_text().strip() == '280' and int(path.with_name('flags').read_text(), 16) & 1:
                    channels.append(path.parent.name)
            except FileNotFoundError:
                continue
    channels = channels or []
    return [('USB-CDC', p) for p in sorted(set(usb))] + [('CAN', c) for c in sorted(set(channels))]


def open_client(args, link):
    kind, address = link
    if kind == 'USB-CDC':
        transport = SerialTransport(address)
        transport.port.timeout = .010
        transport.port.write_timeout = .035
    else:
        filters = [{'can_id': base | args.node, 'can_mask': 0x7ff, 'extended': False}
                   for base in (0x580, 0x180, 0x280, 0x380)]
        bus = can.Bus(interface=args.can_interface, channel=address, bitrate=500000,
                      can_filters=filters, ignore_config=True)
        transport = BoundedCan(bus, args.node)
    # The first twist after T800 reinitializes both drives on the firmware motor bus.
    return Client(transport, timeout=.18)


def can_tilt(imu):
    if not imu.get('valid') or not imu.get('accel_g'):
        return None
    ax, ay, az = imu['accel_g']
    if math.hypot(ax, ay, az) < .05:
        return None
    # Firmware ImuTilt.h mounting transform. CAN exposes raw XYZ without saved leveling.
    x, y, z = az, ax, ay
    roll = (math.degrees(math.atan2(-y, -z)) + 180) % 360 - 180
    return {'roll': roll, 'pitch': math.degrees(math.atan2(x, math.hypot(y, z)))}


class Chassis:
    def __init__(self, args, publish):
        self.args, self.publish = args, publish
        self.available = {}
        self.denied_usb = set()
        self.active = None
        self.client = None
        self.selected = None
        self.requested = None
        self.radio_ok = False
        self.status = {}
        self.tilt = None
        self.owner = None
        self.position = None
        self.token = None
        self.sequence = -1
        self.last_ping = 0
        self.deadline = 0
        self.target = None
        self.speed = .05
        self.acceleration = .2
        self.soft_stop = False
        self.zero_pending = None
        self.coasting = False
        self.hold_wanted = self.hold_enabled = False
        self.stop_pending = False
        self.stopping = False
        self.light_pending = False
        self.error = None
        self.wake = asyncio.Event()
        self.link_lock = asyncio.Lock()
        self.closing = False

    def snapshot(self, peer):
        wheels = self.status.get('wheels', ())
        voltage = next((w['voltage'] for w in wheels if w.get('valid') and w.get('voltage', 0) > 0), None)
        return {'type': 'state', 'links': [{'id': key, 'kind': link[0], 'address': link[1]}
                                          for key, link in self.available.items()],
                'active': self.active, 'ready': self.ready(), 'radio': self.radio_ok,
                'deniedUsb': sorted(self.denied_usb),
                'control': self.token if self.owner is peer else None,
                'busy': self.owner is not None and self.owner is not peer,
                'aiDriving': self.position is not None,
                'hillHold': self.hold_enabled, 'holdWanted': self.hold_wanted, 'holding': self.status.get('holding'),
                'maxSpeed': self.status.get('max_speed', .5),
                'voltage': voltage, 'tilt': self.tilt, 'light': self.status.get('led'), 'error': self.error}

    def ready(self):
        return (self.radio_ok and bool(self.status.get('ready'))
                and not self.status.get('release_pending') and self.error != 'checking')

    def arm(self, peer):
        if not self.ready() or self.owner is not None or self.requested or self.stop_pending or self.stopping:
            return
        self.owner, self.token = peer, secrets.token_urlsafe(12)
        self.sequence, self.last_ping = -1, time.monotonic()
        return self.token

    def release(self, peer, packet=None):
        if peer is not self.owner:
            return
        if packet is None:
            if self.position:
                if self.position.state in ('queued', 'running'):
                    self.position.state = 'interrupted'
                self.position = None
            self.owner = self.token = None
            self.light_pending = False
        elif not self.valid_sequence(packet):
            return
        else:
            self.sequence = packet['seq']
            soft = packet.get('soft', self.soft_stop)
            acceleration = packet.get('acceleration', self.acceleration)
            if type(soft) is bool and type(acceleration) in (int, float) and .01 <= acceleration <= 1:
                self.soft_stop, self.acceleration = soft, acceleration
        parking = self.hold_wanted or self.hold_enabled
        brake = packet is not None and packet.get('brake') is True
        if packet is None:
            self.hold_wanted = False
        if packet is None or self.deadline or self.target or self.coasting or parking or self.zero_pending:
            if packet is not None and (brake or parking or self.soft_stop):
                self.zero_pending = (1.5 if brake else self.acceleration, brake or self.soft_stop)
            else:
                self.zero_pending = None
                self.stop_pending = True
            if self.client and isinstance(self.client.transport, BoundedCan):
                self.client.transport.interrupt.set()
        self.target, self.deadline = None, 0
        self.wake.set()

    def valid_sequence(self, packet):
        seq = packet.get('seq')
        return packet.get('token') == self.token and type(seq) is int and self.sequence < seq <= 2**53 - 1

    def motion(self, peer, packet):
        stamp = packet.get('stamp')
        axes = (packet.get('forward'), packet.get('turn'))
        speed = packet.get('speed', .05)
        acceleration = packet.get('acceleration', .2)
        soft = packet.get('soft', False)
        if (peer is not self.owner or not self.valid_sequence(packet) or type(stamp) is not int
                or type(speed) not in (int, float) or not .005 <= speed <= .5
                or type(acceleration) not in (int, float) or not .01 <= acceleration <= 1
                or type(soft) is not bool
                or not 0 <= monotonic_ms() - stamp <= PACKET_AGE_MS
                or any(type(axis) not in (int, float) or not -1 <= axis <= 1 for axis in axes) or not any(axes)):
            return
        now = time.monotonic()
        if self.deadline and now >= self.deadline:
            self.release(peer)
            self.publish()
            return
        self.sequence = packet['seq']
        self.deadline = now + INPUT_TIMEOUT
        self.target = axes
        self.speed, self.acceleration, self.soft_stop = speed, acceleration, soft
        self.wake.set()

    def select(self, peer, key):
        if (self.owner is None or self.owner is peer) and isinstance(key, str) and key in self.available:
            if key != self.active:
                if self.owner is not None:
                    self.release(self.owner)
                self.requested = key
                self.wake.set()

    async def drop_link(self):
        self.radio_ok = False
        if self.owner is not None:
            self.release(self.owner)
        if self.client:
            try:
                await asyncio.to_thread(self.client.stop)
            except IO_ERRORS:
                LOG.warning('Hard stop could not be sent on %s', self.active)
            try:
                await asyncio.to_thread(self.client.close)
            except IO_ERRORS:
                LOG.warning('Failed to close %s', self.active)
        self.active = self.client = None
        self.zero_pending = None
        self.coasting = self.hold_enabled = self.hold_wanted = False
        self.stopping = False
        self.status, self.tilt, self.radio_ok, self.stop_pending = {}, None, False, False

    async def stop(self):
        self.stop_pending = False
        self.stopping = True
        self.zero_pending = None
        self.coasting = self.hold_enabled = self.hold_wanted = False
        if isinstance(self.client.transport, BoundedCan):
            self.client.transport.interrupt.clear()
        await asyncio.to_thread(self.client.stop)

    def probe(self, link):
        client = open_client(self.args, link)
        try:
            return client.status()
        finally:
            client.close()

    async def discover(self):
        try:
            links = await asyncio.to_thread(candidates, self.args)
        except OSError as exc:
            LOG.warning('Interface discovery failed: %s', exc)
            return
        found = {f'{kind}:{address}': (kind, address) for kind, address in links}
        denied_usb = set()
        for key in self.available.keys() - found.keys():
            if key != self.active:
                self.available.pop(key)
        for key, link in found.items():
            async with self.link_lock:
                if self.closing or key == self.active:
                    continue
                try:
                    await asyncio.to_thread(self.probe, link)
                    self.available[key] = link
                except IO_ERRORS + (ValueError,) as exc:
                    self.available.pop(key, None)
                    if link[0] == 'USB-CDC' and getattr(exc, 'errno', None) in (errno.EACCES, errno.EPERM):
                        denied_usb.add(link[1])
                        if link[1] not in self.denied_usb:
                            LOG.warning('Permission denied on %s. Check the service account groups.', key)
                    else:
                        LOG.debug('No Lyo-D42 response on %s: %s', key, exc)
        self.denied_usb = denied_usb
        self.publish()
        self.wake.set()

    async def activate(self, key):
        self.client = await asyncio.to_thread(open_client, self.args, self.available[key])
        self.active = key
        self.status = await asyncio.to_thread(self.client.status)
        await asyncio.to_thread(self.client.stop)
        await asyncio.to_thread(self.client.disable_wifi)
        self.radio_ok = True
        self.error = None
        self.update_tilt()
        LOG.info('Active chassis link %s', key)

    def update_tilt(self):
        tilt = self.status.get('tilt', {})
        if tilt.get('valid'):
            self.tilt = {'roll': tilt['roll'], 'pitch': tilt['pitch']}
        elif self.available[self.active][0] == 'USB-CDC':
            self.tilt = None

    async def read_status(self):
        status = await asyncio.to_thread(self.client.status)
        if self.status.get('boot_id') != status.get('boot_id'):
            raise ConnectionResetError('Chassis rebooted')
        self.status = status
        if self.error == 'checking':
            self.error = None
        if not status.get('enabled') and not status.get('release_pending'):
            self.stopping = False
            self.coasting = False
            if self.hold_enabled:
                self.hold_wanted = False
            self.hold_enabled = False
        self.update_tilt()

    def begin_position(self, owner, action):
        if self.closing or not self.arm(owner):
            return False
        self.position = action
        self.wake.set()
        self.publish()
        return True

    def finish_position(self, state, detail=''):
        self.position.state, self.position.detail = state, detail
        self.release(self.owner)
        self.publish()

    async def step_position(self, now):
        action = self.position
        if action.state == 'queued':
            command = self.client.move if action.method == 'move' else self.client.turn
            await asyncio.to_thread(command, action.target, action.speed, action.acceleration)
            if self.position is action:
                action.state = 'running'
        elif now >= action.poll_at:
            await self.read_status()
            if self.position is not action:
                return
            action.poll_at = time.monotonic() + .15
            status = self.status
            wheels = status.get('wheels', [])
            if not status.get('ready') or len(wheels) != 2 or not all(w.get('valid') for w in wheels):
                self.finish_position('interrupted', 'Chassis feedback unavailable')
            elif status.get('state') == 'completed':
                self.finish_position('completed')
            elif not status.get('enabled'):
                if self.available[self.active][0] == 'CAN':
                    self.finish_position('ended_unconfirmed', 'CAN reports drives disabled')
                else:
                    self.finish_position('interrupted', status.get('state', 'Drives disabled'))
            elif 'state' in status and status['state'] != 'position':
                self.finish_position('interrupted', status['state'])
        elif now >= action.heartbeat_at:
            action.heartbeat_at = now + .05
            try:
                await asyncio.to_thread(self.client.heartbeat)
            except DeviceError:
                # Completion may disable the drives between status and heartbeat.
                # Read the outcome once; an enabled drive rejecting T810 is a fault.
                await self.read_status()
                if self.position is action:
                    if self.status.get('enabled'):
                        raise
                    action.poll_at = 0
        else:
            try:
                await asyncio.wait_for(self.wake.wait(), .02)
            except TimeoutError:
                pass

    async def check_after_error(self, exc):
        # Keep the verified transport open. Retire ambiguous motion before probing it.
        LOG.warning('Command on %s failed (%s); checking chassis status', self.active, exc)
        self.error = 'checking'
        if self.owner is not None:
            self.release(self.owner)
        self.publish()
        await self.stop()
        for attempt in range(2):
            await asyncio.sleep(.025)
            try:
                await self.read_status()
                self.error = 'commandError'
                self.publish()
                return
            except TimeoutError as probe_error:
                if attempt:
                    if isinstance(probe_error, CanReplyTimeout) and probe_error.received:
                        # The node answered, but telemetry is incomplete. Keep it open
                        # and wait for a full status before accepting new motion.
                        self.status = {}
                        self.tilt = None
                        self.publish()
                        return
                    raise

    async def run(self):
        scan_at = status_at = imu_at = radio_at = motion_at = heartbeat_at = 0
        scan = None
        try:
            while not self.closing:
                self.wake.clear()
                now = time.monotonic()
                if self.position and (now >= self.position.expires or now - self.last_ping >= AI_PING_TIMEOUT):
                    self.finish_position('interrupted', 'Action deadline or client heartbeat expired')
                ping_timeout = INPUT_TIMEOUT if self.coasting or self.hold_enabled else 1
                if self.owner is not None and (now - self.last_ping > ping_timeout or self.deadline and now >= self.deadline):
                    self.release(self.owner)
                    self.publish()
                key = self.active
                try:
                    if self.stop_pending and self.client:
                        await self.stop()
                        # T800 returns on transmission. Give the firmware tick a chance
                        # to handle it, then verify release before dispatching a new target.
                        await asyncio.sleep(.015)
                        await self.read_status()
                        status_at = now + (.05 if self.stopping else 1)
                        self.publish()
                    elif self.position:
                        await self.step_position(now)
                    elif self.requested:
                        key, self.requested = self.requested, None
                        self.selected = key
                        async with self.link_lock:
                            if self.closing or key not in self.available:
                                continue
                            await self.drop_link()
                            await self.activate(key)
                        radio_at = now + 10
                        self.publish()
                    elif self.client and self.zero_pending:
                        acceleration, smooth = self.zero_pending
                        self.zero_pending = None
                        if isinstance(self.client.transport, BoundedCan):
                            self.client.transport.interrupt.clear()
                        await asyncio.to_thread(self.client.twist, 0, 0, acceleration, smooth)
                        self.coasting = smooth
                        status_at = now
                        heartbeat_at = now + .05
                    elif self.client and self.hold_enabled != self.hold_wanted and self.owner is not None:
                        enabled = self.hold_wanted
                        await asyncio.to_thread(self.client.hill_hold, enabled)
                        self.hold_enabled = enabled
                        self.publish()
                    elif self.client and self.target and not self.stopping and self.ready() and now >= motion_at:
                        forward, turn = self.target
                        self.target = None
                        speed = min(self.speed, self.status.get('max_speed', .5)) / max(1, abs(forward) + abs(turn))
                        yaw = turn * speed * 2 / TRACK
                        await asyncio.to_thread(self.client.twist, forward * speed, -yaw if forward < 0 else yaw,
                                                self.acceleration, self.soft_stop)
                        self.coasting = False
                        if self.error:
                            self.error = None
                            self.publish()
                        motion_at = now + .04
                    elif self.client and self.light_pending:
                        self.light_pending = False
                        brightness = 0 if self.status.get('led', 0) > 0 else 1
                        await asyncio.to_thread(self.client.light, brightness)
                        self.status['led'] = brightness
                        self.publish()
                    elif self.client and now >= status_at:
                        status_at = now + (.1 if self.stopping or self.coasting else 1)
                        await self.read_status()
                        if not self.ready() and self.owner is not None:
                            self.release(self.owner)
                        self.publish()
                    elif (self.client and self.owner is not None and not self.deadline and
                          (self.hold_enabled or self.coasting) and now >= heartbeat_at):
                        heartbeat_at = now + .05
                        try:
                            await asyncio.to_thread(self.client.heartbeat)
                        except DeviceError:
                            # A ramp can finish between the status sample and T810.
                            await self.read_status()
                            if self.status.get('enabled'):
                                raise
                            self.hold_wanted = False
                            self.publish()
                    elif self.client and self.available[key][0] == 'CAN' and now >= imu_at:
                        imu_at = now + 1
                        try:
                            self.tilt = can_tilt(await asyncio.to_thread(self.client.imu))
                        except (TimeoutError, DeviceError):
                            self.tilt = None
                        self.publish()
                    elif self.client and self.available[key][0] == 'CAN' and not self.deadline and now >= radio_at:
                        # CAN has no boot ID. Cover a reboot between status polls while idle.
                        radio_at = now + 10
                        await asyncio.to_thread(self.client.disable_wifi)
                    elif not self.client and self.available:
                        self.requested = self.selected if self.selected in self.available else next(iter(self.available))
                    elif now >= scan_at and (scan is None or scan.done()):
                        if scan is not None:
                            scan.result()
                        scan_at = now + 3
                        scan = asyncio.create_task(self.discover())
                    else:
                        try:
                            await asyncio.wait_for(self.wake.wait(), .02)
                        except TimeoutError:
                            pass
                except StopRequested:
                    continue
                except IO_ERRORS + (ValueError,) as exc:
                    if self.position:
                        self.finish_position('interrupted', str(exc))
                    if self.radio_ok and isinstance(exc, (TimeoutError, DeviceError)):
                        try:
                            await self.check_after_error(exc)
                            continue
                        except IO_ERRORS as probe_error:
                            LOG.warning('Chassis verification failed: %s', probe_error)
                    LOG.warning('Chassis I/O failed on %s: %s', key, exc)
                    self.error = 'linkError'
                    await self.drop_link()
                    self.available.pop(key, None)
                    self.publish()
        finally:
            await self.drop_link()
            if scan is not None:
                await scan

    def close(self):
        self.closing = True
        if self.owner is not None:
            self.release(self.owner)
        self.wake.set()
