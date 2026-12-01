"""Control ownership and stale-input regression checks. No robot is opened."""

import asyncio
import errno
import time
import unittest
from unittest.mock import Mock, patch

import can
from serial import SerialException

from chassis import BoundedCan, INPUT_TIMEOUT, PACKET_AGE_MS, Chassis, can_tilt, monotonic_ms
from lyo_d42 import Client, DeviceError


class ControlTest(unittest.TestCase):
    def setUp(self):
        self.chassis = Chassis(None, lambda: None)
        self.chassis.status = {'ready': True}
        self.chassis.radio_ok = True
        self.peer = object()
        self.token = self.chassis.arm(self.peer)

    def packet(self, seq, **changes):
        return dict({'seq': seq, 'token': self.token, 'stamp': monotonic_ms(),
                     'forward': 1, 'turn': 0}, **changes)

    def test_other_peer_cannot_drive_or_take_control(self):
        other = object()
        self.assertIsNone(self.chassis.arm(other))
        self.chassis.motion(other, self.packet(1))
        self.assertIsNone(self.chassis.target)

    def test_release_fences_out_of_order_motion(self):
        self.chassis.motion(self.peer, self.packet(1))
        self.assertEqual(self.chassis.target, (1, 0))
        self.chassis.release(self.peer, self.packet(3))
        self.chassis.motion(self.peer, self.packet(2))
        self.assertTrue(self.chassis.stop_pending)
        self.assertIsNone(self.chassis.target)

    def test_old_pose_cannot_rearm_after_input_timeout(self):
        self.chassis.motion(self.peer, self.packet(1))
        self.chassis.deadline = time.monotonic() - INPUT_TIMEOUT
        self.chassis.motion(self.peer, self.packet(2))
        self.assertTrue(self.chassis.stop_pending)
        self.assertIsNone(self.chassis.owner)
        self.assertIsNone(self.chassis.arm(self.peer))
        self.chassis.stop_pending = False
        self.assertNotEqual(self.chassis.arm(self.peer), self.token)
        self.chassis.motion(self.peer, self.packet(3))
        self.assertIsNone(self.chassis.target)

    def test_stale_stamp_and_invalid_axes_are_ignored(self):
        self.chassis.motion(self.peer, self.packet(1, stamp=monotonic_ms() - PACKET_AGE_MS - 1))
        self.chassis.motion(self.peer, self.packet(2, forward=2))
        self.assertIsNone(self.chassis.target)

    def test_can_tilt_uses_firmware_mounting_axes(self):
        self.assertIsNone(can_tilt({'valid': False}))
        self.assertEqual(can_tilt({'valid': True, 'accel_g': (0, -1, 0)}), {'roll': 0, 'pitch': 0})
        tilt = can_tilt({'valid': True, 'accel_g': (0, -1, 1)})
        self.assertAlmostEqual(tilt['pitch'], 45)

    def test_invalid_drive_settings_cannot_renew_input(self):
        for bad in ({'speed': .51}, {'acceleration': 0}, {'speed': float('nan')}, {'soft': 1}):
            self.chassis.motion(self.peer, self.packet(1, **bad))
        self.assertIsNone(self.chassis.target)
        self.assertEqual(self.chassis.deadline, 0)


class DiscoveryTest(unittest.IsolatedAsyncioTestCase):
    async def test_usb_permission_failure_clears_on_unplug_or_recovery(self):
        chassis = Chassis(None, lambda: None)
        usb = ('USB-CDC', '/dev/ttyACM0')
        denied = SerialException(errno.EACCES, 'Permission denied')
        with patch('chassis.candidates', return_value=[usb]) as ports, patch.object(chassis, 'probe') as probe:
            probe.side_effect = denied
            with self.assertLogs('chassis', level='WARNING') as messages:
                await chassis.discover()
                await chassis.discover()
            self.assertEqual(len(messages.output), 1)
            self.assertEqual(chassis.snapshot(None)['deniedUsb'], [usb[1]])
            self.assertFalse(chassis.available)
            ports.return_value = []
            await chassis.discover()
            self.assertFalse(chassis.snapshot(None)['deniedUsb'])
            ports.return_value = [usb]
            with self.assertLogs('chassis', level='WARNING'):
                await chassis.discover()
            probe.side_effect = None
            await chassis.discover()
            self.assertFalse(chassis.snapshot(None)['deniedUsb'])
            self.assertIn('USB-CDC:/dev/ttyACM0', chassis.available)


class TapTest(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.robot = Mock()
        self.status = {'ready': True, 'enabled': False, 'boot_id': 1}
        self.robot.status.return_value = self.status
        self.chassis = Chassis(None, lambda: None)
        self.key = 'USB-CDC:test'
        self.chassis.available[self.key] = ('USB-CDC', 'test')
        self.chassis.active = self.key
        self.chassis.client = self.robot
        self.chassis.radio_ok = True
        self.chassis.status = self.status
        self.peer = object()
        self.token = self.chassis.arm(self.peer)
        scan = patch('chassis.candidates', return_value=[])
        scan.start()
        self.addCleanup(scan.stop)
        self.worker = asyncio.create_task(self.chassis.run())
        await self.until(lambda: self.robot.status.called)

    async def asyncTearDown(self):
        self.chassis.close()
        await self.worker

    async def until(self, predicate):
        async with asyncio.timeout(2):
            while not predicate():
                await asyncio.sleep(.005)

    def press(self, seq):
        self.chassis.motion(self.peer, {'seq': seq, 'token': self.token, 'forward': 1,
                                       'turn': 0, 'stamp': monotonic_ms()})

    async def test_one_press_release_with_late_status_keeps_port(self):
        self.press(1)
        await self.until(lambda: self.robot.twist.called)
        self.robot.status.side_effect = [TimeoutError('late status after stop'), self.status]
        self.chassis.release(self.peer, {'seq': 2, 'token': self.token})
        await self.until(lambda: self.chassis.error == 'commandError')
        self.assertIs(self.chassis.client, self.robot)
        self.robot.close.assert_not_called()
        self.assertTrue(self.robot.stop.called)
        self.assertEqual(self.robot.twist.call_count, 1)

    async def test_rejected_drive_checks_status_without_resending(self):
        self.robot.twist.side_effect = DeviceError('stop pending')
        self.press(1)
        await self.until(lambda: self.chassis.error == 'commandError')
        self.assertIsNone(self.chassis.owner)
        self.robot.close.assert_not_called()
        self.assertEqual(self.robot.twist.call_count, 1)

    async def test_partial_stick_travel_scales_both_axes(self):
        self.chassis.motion(self.peer, {'seq': 1, 'token': self.token, 'forward': .25, 'turn': -.125,
                                       'speed': .4, 'stamp': monotonic_ms()})
        await self.until(lambda: self.robot.twist.called)
        v, yaw, *_ = self.robot.twist.call_args.args
        self.assertAlmostEqual(v, .1)
        self.assertAlmostEqual(yaw * .159 / 2, -.05)

    async def test_reverse_curve_and_brake(self):
        self.chassis.motion(self.peer, {'seq': 1, 'token': self.token, 'forward': -1, 'turn': 1,
                                       'speed': .5, 'acceleration': .6, 'soft': True, 'stamp': monotonic_ms()})
        await self.until(lambda: self.robot.twist.called)
        v, yaw, acceleration, smooth = self.robot.twist.call_args.args
        self.assertAlmostEqual(v, -.25)
        self.assertAlmostEqual(yaw * .159 / 2, -.25)
        self.assertEqual((acceleration, smooth), (.6, True))
        self.chassis.release(self.peer, {'seq': 2, 'token': self.token, 'brake': True})
        await self.until(lambda: self.robot.twist.call_count == 2)
        self.robot.twist.assert_called_with(0, 0, 1.5, True)

    async def test_disconnect_releases_idle_hill_hold(self):
        self.status['enabled'] = True
        self.chassis.hold_wanted = True
        self.chassis.wake.set()
        await self.until(lambda: self.robot.heartbeat.called)
        self.robot.hill_hold.assert_called_once_with(True)
        self.assertTrue(self.chassis.hold_enabled)
        self.chassis.release(self.peer)
        await self.until(lambda: self.robot.stop.called)
        self.assertFalse(self.chassis.hold_wanted)
        self.assertFalse(self.chassis.hold_enabled)

    async def test_can_release_sends_stop_while_drive_ack_is_missing(self):
        channel = self.id()
        with can.Bus(interface='virtual', channel=channel) as host, can.Bus(interface='virtual', channel=channel) as node:
            self.robot.transport = BoundedCan(host, 1)
            client = Client(self.robot.transport, timeout=2)
            self.robot.twist.side_effect = client.twist
            self.robot.stop.side_effect = client.stop
            self.press(1)
            drive = await asyncio.to_thread(node.recv, .5)
            self.assertIsNotNone(drive)
            self.assertEqual(drive.data[1] & 0x7f, 4)
            self.chassis.release(self.peer, {'seq': 2, 'token': self.token})
            stop = await asyncio.to_thread(node.recv, .5)
            self.assertIsNotNone(stop)
            self.assertEqual(stop.data[1] & 0x7f, 0)
            await self.until(lambda: not self.chassis.stopping)
            self.assertIsNone(self.chassis.error)
            self.robot.close.assert_not_called()
            self.robot.stop.side_effect = None

    async def test_unanswered_status_probes_report_link_loss(self):
        self.robot.twist.side_effect = TimeoutError('late drive')
        self.robot.status.side_effect = TimeoutError('unplugged')
        self.press(1)
        await self.until(lambda: self.chassis.client is None)
        self.assertEqual(self.chassis.error, 'linkError')
        self.robot.close.assert_called_once()


if __name__ == '__main__':
    unittest.main()
