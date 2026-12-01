"""Capture the latest USB camera frame in a thread shared by all viewers."""

import asyncio
import re
import sys
import threading
import time
from fractions import Fraction
from pathlib import Path

import cv2
import numpy as np
from aiortc import VideoStreamTrack
from av import VideoFrame


class Camera:
    def __init__(self, args):
        self.args = args
        self.sample = (0, None)
        self.closed = threading.Event()
        self.changed = asyncio.Event()
        self.thread = threading.Thread(target=self.capture, name='usb-camera')

    def start(self):
        self.loop = asyncio.get_running_loop()
        self.thread.start()

    def publish(self, frame):
        self.sample = (time.monotonic(), frame)
        self.loop.call_soon_threadsafe(self.changed.set)

    def sources(self):
        if self.args.camera == 'off':
            return []
        if self.args.camera != 'auto':
            source = self.args.camera
            return [int(source) if source.isdecimal() else source]
        if sys.platform != 'linux':
            return [0]
        devices = sorted(Path('/dev/v4l/by-id').glob('*-video-index0'))
        if not devices:
            devices = [p for p in sorted(Path('/sys/class/video4linux').glob('video*'))
                       if re.search(r'/usb\d+/', p.resolve().as_posix())]
        return [int(p.resolve().name.removeprefix('video')) for p in devices
                if p.resolve().name.removeprefix('video').isdecimal()]

    def capture(self):
        while not self.closed.is_set():
            for source in self.sources():
                if self.closed.is_set():
                    return
                cap = cv2.VideoCapture(source, cv2.CAP_V4L2 if sys.platform == 'linux' else cv2.CAP_ANY)
                try:
                    if not cap.isOpened():
                        continue
                    cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc(*'MJPG'))
                    cap.set(cv2.CAP_PROP_FRAME_WIDTH, self.args.width)
                    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, self.args.height)
                    cap.set(cv2.CAP_PROP_FPS, self.args.fps)
                    cap.set(cv2.CAP_PROP_BUFFERSIZE, 1)
                    while not self.closed.is_set():
                        ok, frame = cap.read()
                        if not ok:
                            break
                        h, w = frame.shape[:2]
                        scale = min(1, self.args.width / w, self.args.height / h)
                        size = (max(2, int(w * scale) // 2 * 2), max(2, int(h * scale) // 2 * 2))
                        if size != (w, h):
                            frame = cv2.resize(frame, size, interpolation=cv2.INTER_AREA)
                        self.publish(frame)
                except cv2.error:
                    pass
                finally:
                    cap.release()
                    self.sample = (0, None)
            self.closed.wait(1)

    def latest(self):
        captured, frame = self.sample
        return frame if time.monotonic() - captured < 1 else None

    async def next_frame(self, previous, earliest):
        try:
            async with asyncio.timeout(.5):
                while True:
                    self.changed.clear()
                    captured, frame = self.sample
                    if (captured > previous and captured >= earliest and frame is not None
                            and time.monotonic() - captured < 1):
                        return captured, frame
                    await self.changed.wait()
        except TimeoutError:
            return previous, None


class CameraTrack(VideoStreamTrack):
    def __init__(self, camera):
        super().__init__()
        self.camera = camera
        self.black = np.zeros((camera.args.height, camera.args.width, 3), dtype=np.uint8)
        self.started = time.monotonic()
        self.due = 0
        self.previous = 0

    async def recv(self):
        # Only pace a camera running faster than requested. Slow consumers skip old frames.
        period = 1 / self.camera.args.fps
        self.previous, source = await self.camera.next_frame(self.previous, self.due - .003)
        if source is not None:
            self.due = max(self.due + period, self.previous + period / 2)
        timestamp = time.monotonic()
        frame = await asyncio.to_thread(VideoFrame.from_ndarray, self.black if source is None else source,
                                        format='bgr24')
        frame.pts = int((timestamp - self.started) * 90000)
        frame.time_base = Fraction(1, 90000)
        return frame
