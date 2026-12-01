"""Tools for a local model. Run directly to test one observation or one action."""

import argparse
import asyncio
import json
from pathlib import Path

import aiohttp


class RobotTools:
    def __init__(self, session, base_url):
        self.session = session
        self.api = base_url.rstrip('/') + '/api/ai'

    async def frame(self):
        async with self.session.get(self.api + '/frame.jpg') as response:
            response.raise_for_status()
            return await response.read()

    async def status(self):
        async with self.session.get(self.api + '/status') as response:
            response.raise_for_status()
            return await response.json()

    async def move(self, distance_m, *, running=None, **settings):
        return await self._run({'op': 'move', 'distance_m': distance_m, **settings}, running)

    async def turn(self, degrees, *, running=None, **settings):
        return await self._run({'op': 'turn', 'degrees': degrees, **settings}, running)

    async def stop(self):
        async with self.session.post(self.api + '/stop', json={}) as response:
            response.raise_for_status()
            return await response.json()

    async def _run(self, action, running=None):
        async with self.session.ws_connect(self.api + '/control') as ws:
            await ws.send_json(action)
            while True:
                reply = await ws.receive_json(timeout=2)
                if reply['state'] not in ('queued', 'running'):
                    return reply
                if running is not None and reply['state'] == 'running':
                    running.set()
                await asyncio.sleep(.1)
                await ws.send_json({'op': 'ping'})


async def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--url', default='http://127.0.0.1:8080')
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('status')
    commands.add_parser('stop')
    commands.add_parser('frame').add_argument('output', type=Path)
    for name, unit in [('move', 'meters'), ('turn', 'degrees')]:
        cmd = commands.add_parser(name)
        cmd.add_argument('target', type=float, help=unit)
        cmd.add_argument('--speed', type=float, default=.05, help='wheel speed in m/s')
        cmd.add_argument('--accel', type=float, default=.2, help='wheel acceleration in m/s²')
        cmd.add_argument('--timeout', type=float, default=30, help='action deadline in seconds')
    args = parser.parse_args()
    async with aiohttp.ClientSession() as session:
        robot = RobotTools(session, args.url)
        if args.command == 'frame':
            args.output.write_bytes(await robot.frame())
            print(args.output)
            return
        if args.command == 'status':
            result = await robot.status()
        elif args.command == 'stop':
            result = await robot.stop()
        else:
            command = robot.move if args.command == 'move' else robot.turn
            result = await command(args.target, speed_mps=args.speed, accel_mps2=args.accel, timeout_s=args.timeout)
        print(json.dumps(result, indent=2))
        if args.command in ('move', 'turn') and result['state'] != 'completed':
            raise SystemExit(1)


if __name__ == '__main__':
    asyncio.run(main())
