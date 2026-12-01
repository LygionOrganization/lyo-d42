"""Drive one step or explore with a local Ollama vision model."""

import argparse
import asyncio
import base64
import json
import math
import sys

import aiohttp

from ai_client import RobotTools


class InvalidDecision(ValueError):
    """The model stream ended without a usable final action."""


async def read_decision(response, choices):
    content = []
    thinking = False
    try:
        async for line in response.content:
            if not line.strip():
                continue
            chunk = json.loads(line)
            if not isinstance(chunk, dict):
                raise InvalidDecision('Invalid Ollama stream record')
            if chunk.get('error'):
                raise RuntimeError(f"Ollama: {chunk['error']}")
            message = chunk.get('message', {})
            if not isinstance(message, dict):
                raise InvalidDecision('Invalid Ollama message')
            thought, answer = message.get('thinking', ''), message.get('content', '')
            if not isinstance(thought, str) or not isinstance(answer, str):
                raise InvalidDecision('Invalid text field in Ollama reply')
            if thought:
                if not thinking:
                    print('Model thinking:', flush=True)
                    thinking = True
                print(thought, end='', flush=True)
            if answer:
                content.append(answer)
            if chunk.get('done') is True:
                if chunk.get('done_reason') == 'length':
                    raise InvalidDecision('Model reached its output limit')
                break
        else:
            raise InvalidDecision('Ollama stream ended before the final record')
    except aiohttp.ClientPayloadError as exc:
        raise InvalidDecision('Incomplete Ollama response body') from exc
    except (json.JSONDecodeError, UnicodeDecodeError) as exc:
        raise InvalidDecision('Malformed Ollama stream record') from exc
    finally:
        if thinking:
            print(flush=True)

    answer = ''.join(content).strip()
    if not answer:
        raise InvalidDecision('Empty final answer from Ollama')
    try:
        plan = json.loads(answer)
    except json.JSONDecodeError as exc:
        raise InvalidDecision(f'Final answer is not JSON: {ascii(answer[:160])}') from exc
    if not isinstance(plan, dict) or set(plan) != {'action'} or plan['action'] not in choices:
        raise InvalidDecision(f'Unexpected action in final answer: {ascii(answer[:160])}')
    return plan['action']


async def choose(session, robot, args, prompt, choices):
    schema = {'type': 'object', 'properties': {'action': {'type': 'string', 'enum': choices}},
              'required': ['action'], 'additionalProperties': False}
    monitoring = 'continue' in choices
    print('Checking the view during motion...' if monitoring else 'Planning from the latest camera frame...', flush=True)
    for attempt in range(1 if monitoring else 2):
        image = base64.b64encode(await robot.frame()).decode('ascii')
        messages = [
            {'role': 'system', 'content': prompt + ' Return a JSON object with exactly one key, "action". '
             'Allowed values: ' + ', '.join(choices) + '.'},
            {'role': 'user', 'content': args.instruction, 'images': [image]},
        ]
        payload = {'model': args.model, 'messages': messages, 'format': schema, 'stream': True}
        if attempt:
            payload['think'] = False
        elif args.show_thinking:
            payload['think'] = True
        async with session.post(args.ollama.rstrip('/') + '/api/chat', json=payload) as response:
            response.raise_for_status()
            try:
                return await read_decision(response, choices)
            except InvalidDecision as exc:
                if monitoring or attempt:
                    raise
                print(f'{exc}. Retrying from a new frame while stationary.', flush=True)


async def watch_motion(session, robot, args, action, running):
    await running.wait()
    prompt = (f'The robot is moving {action}. Inspect this new camera frame. '
              'Choose stop if its path looks obstructed, someone enters it, or visibility is unclear. '
              'Choose continue only to finish the current short action.')
    while True:
        decision = await choose(session, robot, args, prompt, ['stop', 'continue'])
        if decision == 'stop':
            return
        print('In-motion view: continue', flush=True)
        await asyncio.sleep(.1)


async def drive(session, robot, args, action):
    running = asyncio.Event()
    if action in ('forward', 'backward'):
        command = robot.move(args.step_m if action == 'forward' else -args.step_m, running=running)
    else:
        command = robot.turn(15 if action == 'left' else -15, running=running)
    if not args.roam:
        return await command

    motion = asyncio.create_task(command)
    watcher = asyncio.create_task(watch_motion(session, robot, args, action, running))
    try:
        done, _ = await asyncio.wait((motion, watcher), return_when=asyncio.FIRST_COMPLETED)
        if watcher in done:
            try:
                await watcher
            except InvalidDecision as exc:
                return {'state': 'interrupted', 'detail': str(exc)}
            return {'state': 'interrupted', 'detail': 'Visual stop requested'}
        return await motion
    finally:
        # Closing this action's WebSocket requests a hard stop. It cannot stop a new owner.
        for task in (motion, watcher):
            task.cancel()
        await asyncio.gather(motion, watcher, return_exceptions=True)


async def explore(session, robot, args):
    step = 0
    recent = []
    while True:
        step += 1
        prompt = (f'Choose one action for this indoor robot. Forward/backward move {args.step_m:g} m. '
                  'Left/right rotate in place 15 degrees. Choose wait if the view or request is unclear. '
                  'The camera faces forward. For exploration, turn to inspect another direction when blocked.')
        if recent:
            prompt += ' Recent completed actions, oldest first: ' + ', '.join(recent)
        action = await choose(session, robot, args, prompt, ['wait', 'forward', 'backward', 'left', 'right'])
        print(f'Step {step}: {action}' if args.roam else f'Selected action: {action}', flush=True)
        if args.execute and action != 'wait':
            result = await drive(session, robot, args, action)
            print(json.dumps(result), flush=True)
            if result['state'] != 'completed':
                return 1
            recent = (recent + [action])[-6:]
        if not args.roam:
            return
        await asyncio.sleep(1 if action == 'wait' or not args.execute else .25)


async def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--url', default='http://127.0.0.1:8080', help='teleop service')
    parser.add_argument('--ollama', default='http://127.0.0.1:11434')
    parser.add_argument('--model', required=True, help='installed vision model name')
    parser.add_argument('--execute', action='store_true', help='execute the selected step')
    parser.add_argument('--show-thinking', action='store_true', help='ask Ollama to emit live thinking (supported models)')
    parser.add_argument('--roam', action='store_true', help='keep observing and choosing actions until stopped')
    parser.add_argument('--minutes', type=float, help='optional total duration for --roam, including inference')
    parser.add_argument('--step-m', type=float, help='straight step in meters (default: 0.05, or 0.15 with --roam)')
    parser.add_argument('instruction')
    args = parser.parse_args()
    if args.minutes is not None and (not args.roam or not math.isfinite(args.minutes) or args.minutes <= 0):
        parser.error('--minutes requires --roam and a finite positive duration')
    if args.step_m is None:
        args.step_m = .15 if args.roam else .05
    if not .001 <= args.step_m <= 32.767:
        parser.error('--step-m must be in [0.001, 32.767]')
    async with aiohttp.ClientSession() as session:
        robot = RobotTools(session, args.url)
        if args.minutes is None:
            return await explore(session, robot, args)
        run = asyncio.create_task(explore(session, robot, args))
        try:
            done, _ = await asyncio.wait((run,), timeout=args.minutes * 60)
            if done:
                return await run
            print('Roaming duration reached.', flush=True)
        finally:
            run.cancel()
            await asyncio.gather(run, return_exceptions=True)


if __name__ == '__main__':
    try:
        raise SystemExit(asyncio.run(main()))
    except KeyboardInterrupt:
        print('Stopped by operator.')
    except (InvalidDecision, aiohttp.ClientError, TimeoutError, RuntimeError) as exc:
        sys.exit(f'Vision control stopped: {exc}')
