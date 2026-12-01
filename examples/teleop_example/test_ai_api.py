"""Exercise model clients over loopback HTTP and WebSocket with a simulated chassis."""

import asyncio
import io
import json
import sys
import time
import unittest
from contextlib import redirect_stdout
from types import SimpleNamespace
from unittest.mock import Mock, patch

import cv2
import numpy as np
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

from ai_api import ModelAPI
from ai_client import RobotTools
import ai_vision
from camera import Camera
from chassis import Chassis
from server import Teleop


class ModelTest(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.camera = Camera(SimpleNamespace())
        self.chassis = chassis = Chassis(None, lambda: None)
        chassis.active = 'USB-CDC:sim'
        chassis.available[chassis.active] = ('USB-CDC', 'sim')
        self.state = {'ready': True, 'enabled': False, 'state': 'stopped', 'boot_id': 1,
                      'wheels': [{'valid': True}, {'valid': True}]}
        self.robot = Mock()
        self.robot.imu.return_value = {'valid': False}
        self.robot.status.side_effect = self.state.copy
        self.robot.move.side_effect = self.robot.turn.side_effect = lambda *_: self.state.update(enabled=True, state='position')
        self.robot.stop.side_effect = lambda: self.state.update(enabled=False, state='stopped')
        chassis.client, chassis.radio_ok, chassis.status = self.robot, True, self.state.copy()
        app = web.Application()
        ModelAPI(SimpleNamespace(chassis=chassis, camera=self.camera)).register(app)
        self.http = TestClient(TestServer(app))
        await self.http.start_server()
        self.tools = RobotTools(self.http.session, str(self.http.make_url('/')))
        scan = patch('chassis.candidates', return_value=[])
        scan.start()
        self.addCleanup(scan.stop)
        self.worker = asyncio.create_task(chassis.run())
        await self.until(lambda: self.robot.status.called)

    async def asyncTearDown(self):
        self.chassis.close()
        await self.worker
        await self.http.close()

    async def until(self, fn):
        async with asyncio.timeout(3):
            while not fn():
                await asyncio.sleep(.01)

    async def test_observation(self):
        self.assertFalse((await self.tools.status())['camera'])
        self.assertEqual((await self.http.get('/api/ai/frame.jpg')).status, 503)
        self.camera.sample = time.monotonic(), np.zeros((12, 16, 3), dtype=np.uint8)
        frame = cv2.imdecode(np.frombuffer(await self.tools.frame(), np.uint8), cv2.IMREAD_COLOR)
        self.assertEqual(frame.shape, (12, 16, 3))
        async with self.http.get('/api/ai/stream.mjpg') as response:
            self.assertIn('boundary=frame', response.headers['Content-Type'])
            self.assertEqual(await response.content.readline(), b'--frame\r\n')
        self.camera.closed.set()
        self.robot.move.assert_not_called()

    async def test_usb_move_and_can_turn(self):
        for method, target, outcome in [('move', .1, 'completed'), ('turn', -15, 'ended_unconfirmed')]:
            with self.subTest(method=method):
                if method == 'turn':
                    self.chassis.active = 'CAN:sim'
                    self.chassis.available['CAN:sim'] = ('CAN', 'sim')
                task = asyncio.create_task(getattr(self.tools, method)(target))
                await self.until(lambda: getattr(self.robot, method).called)
                await self.until(lambda: self.robot.heartbeat.called)
                self.state.update(enabled=False, state='completed')
                if method == 'turn':
                    del self.state['state']
                self.assertEqual((await task)['state'], outcome)
                getattr(self.robot, method).assert_called_once_with(target, .05, .2)
                await self.until(lambda: not self.chassis.stopping and not self.chassis.stop_pending)
                self.robot.heartbeat.reset_mock()

    async def test_busy_invalid_and_aborted(self):
        self.chassis.arm(object())
        self.assertEqual((await self.tools.move(.1))['state'], 'busy')
        self.assertEqual((await self.tools.turn(400))['state'], 'invalid')
        self.robot.move.assert_not_called()
        self.chassis.release(self.chassis.owner)
        await self.until(lambda: not self.chassis.stop_pending and not self.chassis.stopping)
        ws = await self.http.ws_connect('/api/ai/control')
        await ws.send_json({'op': 'move', 'distance_m': .1})
        await self.until(lambda: self.robot.move.called)
        self.assertIsNone(self.chassis.arm(object()))
        self.robot.stop.reset_mock()
        await ws.close()
        await self.until(lambda: self.robot.stop.called)
        self.assertIsNone(self.chassis.owner)
        self.robot.move.assert_called_once()

    async def test_no_ping_expires_even_with_status_polls(self):
        ws = await self.http.ws_connect('/api/ai/control')
        await ws.send_json({'op': 'move', 'distance_m': .1})
        self.assertEqual((await ws.receive_json())['state'], 'queued')
        await self.until(lambda: self.robot.move.called)
        for _ in range(9):
            await self.tools.status()
            await asyncio.sleep(.1)
        await ws.send_json({'op': 'ping'})
        self.assertEqual((await ws.receive_json())['state'], 'interrupted')
        self.robot.stop.assert_called()
        self.robot.move.assert_called_once()

    async def test_roam_watches_live_motion_and_stops(self):
        images = []
        async def model(request):
            prompt = await request.json()
            images.append(prompt['messages'][1]['images'][0])
            options = prompt['format']['properties']['action']['enum']
            if 'stop' in options:
                self.assertEqual(self.chassis.position.state, 'running')
                action = 'stop'
            else:
                action = 'forward'
            return web.json_response({'message': {'content': json.dumps({'action': action})}, 'done': True})

        def move(*_):
            self.state.update(enabled=True, state='position')
            self.camera.sample = time.monotonic(), np.full((12, 16, 3), 255, np.uint8)

        self.robot.move.side_effect = move
        self.camera.sample = time.monotonic(), np.zeros((12, 16, 3), np.uint8)
        app = web.Application()
        app.router.add_post('/api/chat', model)
        async with TestServer(app) as ollama:
            args = SimpleNamespace(ollama=str(ollama.make_url('/')), instruction='Explore', model='test',
                                   roam=True, execute=True, step_m=.15, show_thinking=False)
            self.assertEqual(await ai_vision.explore(self.http.session, self.tools, args), 1)
        self.assertEqual(len(set(images)), 2)
        await self.until(lambda: self.robot.stop.called)
        self.robot.move.assert_called_once_with(.15, .05, .2)

    async def test_empty_final_replans_and_streams_thinking_before_action(self):
        requests = []
        thought_displayed = asyncio.Event()
        output = io.StringIO()
        async def model(request):
            data = await request.json()
            requests.append(data)
            if len(requests) == 1:
                self.camera.sample = time.monotonic(), np.full((12, 16, 3), 255, np.uint8)
                return web.json_response({'message': {'thinking': '{"action":"forward"}', 'content': ''}, 'done': True})
            stream = web.StreamResponse(headers={'Content-Type': 'application/x-ndjson'})
            await stream.prepare(request)
            await stream.write(b'{"message":{"thinking":"Checking clearance."},"done":false}\n')
            await asyncio.wait_for(thought_displayed.wait(), 2)
            await stream.write(b'{"message":{"content":"{\\"action\\":"},"done":false}\n')
            await stream.write(b'{"message":{"content":"\\"wait\\"}"},"done":true}\n')
            return stream

        self.camera.sample = time.monotonic(), np.zeros((12, 16, 3), np.uint8)
        app = web.Application()
        app.router.add_post('/api/chat', model)
        async with TestServer(app) as ollama:
            args = SimpleNamespace(ollama=str(ollama.make_url('/')), instruction='Explore', model='test', show_thinking=True)
            with redirect_stdout(output):
                task = asyncio.create_task(ai_vision.choose(self.http.session, self.tools, args, 'Choose.', ['forward', 'wait']))
                await self.until(lambda: 'Checking clearance.' in output.getvalue())
                thought_displayed.set()
                self.assertEqual(await task, 'wait')
        self.assertEqual([item['think'] for item in requests], [True, False])
        self.assertNotEqual(requests[0]['messages'][1]['images'], requests[1]['messages'][1]['images'])
        self.robot.move.assert_not_called()

    async def test_invalid_monitor_answer_closes_action_without_retry(self):
        async def model(request):
            return web.json_response({'message': {'thinking': 'continue', 'content': '...'}, 'done': True})
        app = web.Application()
        app.router.add_post('/api/chat', model)
        self.camera.sample = time.monotonic(), np.zeros((12, 16, 3), np.uint8)
        async with TestServer(app) as ollama:
            args = SimpleNamespace(ollama=str(ollama.make_url('/')), model='test', instruction='Explore',
                                   step_m=.15, roam=True, show_thinking=True)
            result = await ai_vision.drive(self.http.session, self.tools, args, 'forward')
        self.assertEqual(result['state'], 'interrupted')
        self.assertIn('Final answer is not JSON', result['detail'])
        await self.until(lambda: self.robot.stop.called)
        self.robot.move.assert_called_once()

    async def test_truncated_plans_never_start_motion(self):
        requests = 0
        async def model(request):
            nonlocal requests
            requests += 1
            return web.json_response({'message': {'content': '{"action":"left"}'}, 'done': False})
        app = web.Application()
        app.router.add_post('/api/chat', model)
        self.camera.sample = time.monotonic(), np.zeros((12, 16, 3), np.uint8)
        async with TestServer(app) as ollama:
            args = SimpleNamespace(ollama=str(ollama.make_url('/')), model='test', instruction='Explore',
                                   step_m=.15, roam=True, execute=True, show_thinking=False)
            with self.assertRaisesRegex(ai_vision.InvalidDecision, 'before the final record'):
                await ai_vision.explore(self.http.session, self.tools, args)
        self.assertEqual(requests, 2)
        self.robot.turn.assert_not_called()
        self.robot.move.assert_not_called()

    async def test_roam_replans_after_completion_and_drops_slow_monitor(self):
        plans = iter(['left', 'forward'])
        checks = 0
        async def choose(_session, _robot, _args, _prompt, choices):
            nonlocal checks
            if 'stop' not in choices:
                return next(plans)
            checks += 1
            if checks == 1:
                self.state.update(enabled=False, state='completed')
                await asyncio.Future()
            return 'stop'

        args = SimpleNamespace(instruction='Explore', roam=True, execute=True, step_m=.1)
        with patch.object(ai_vision, 'choose', side_effect=choose):
            self.assertEqual(await asyncio.wait_for(ai_vision.explore(None, self.tools, args), 5), 1)
        self.robot.turn.assert_called_once_with(15, .05, .2)
        self.robot.move.assert_called_once_with(.1, .05, .2)

    async def test_roam_time_limit_closes_active_motion(self):
        async def choose(_session, _robot, _args, _prompt, choices):
            if 'stop' in choices:
                await asyncio.Future()
            return 'forward'
        argv = ['ai_vision.py', '--url', str(self.http.make_url('/')), '--model', 'test',
                '--roam', '--minutes', '.015', '--execute', 'Explore']
        with patch.object(ai_vision, 'choose', side_effect=choose), patch.object(sys, 'argv', argv):
            await ai_vision.main()
        await self.until(lambda: self.robot.stop.called)
        self.robot.move.assert_called_once()

    async def test_missing_ack_never_replays_relative_move(self):
        self.robot.move.side_effect = TimeoutError('Position ACK missing')
        result = await self.tools.move(.1)
        self.assertEqual(result['state'], 'interrupted')
        self.robot.move.assert_called_once()
        self.robot.stop.assert_called()

    async def test_separate_stop_tool(self):
        task = asyncio.create_task(self.tools.move(.1))
        await self.until(lambda: self.robot.move.called)
        self.assertEqual((await self.tools.stop())['state'], 'stop_requested')
        self.assertEqual((await task)['state'], 'interrupted')
        self.assertEqual((await self.tools.stop())['state'], 'no_ai_action')
        self.robot.stop.assert_called()

    async def test_human_stop_and_action_deadline(self):
        port = SimpleNamespace(label='session')
        peer = object()
        teleop = SimpleNamespace(chassis=self.chassis, peers={peer: {}}, publish=lambda: None)
        for human_stop in (True, False):
            task = asyncio.create_task(self.tools.turn(10, timeout_s=2 if human_stop else .2))
            await self.until(lambda: self.robot.turn.called)
            if human_stop:
                Teleop.message(teleop, peer, port, '{"type":"stopAI"}')
            self.assertEqual((await task)['state'], 'interrupted')
            self.robot.turn.assert_called_once()
            self.robot.turn.reset_mock()
            await self.until(lambda: not self.chassis.stop_pending and not self.chassis.stopping)
