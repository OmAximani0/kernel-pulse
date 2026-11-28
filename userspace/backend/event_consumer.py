import asyncio
from collections import deque
import logging
import os
import select
import struct
import threading
import time
from typing import Deque, List, Optional, Set

from fastapi import WebSocket

from userspace.backend.driver_client import (
    EVENT_FMT,
    EVENT_SIZE,
    EVENT_TYPE_MAP,
    KP_DEV_PATH,
)
from userspace.backend.models import EventResponse

logger = logging.getLogger("kernelpulse.consumer")


class EventConsumer:
    def __init__(self, dev_path: str = KP_DEV_PATH, max_cached_events: int = 200):
        self.dev_path = dev_path
        self.max_cached = max_cached_events
        self.event_cache: Deque[EventResponse] = deque(maxlen=max_cached_events)
        self.active_websockets: Set[WebSocket] = set()
        self.running: bool = False
        self.worker_thread: Optional[threading.Thread] = None
        self.loop: Optional[asyncio.AbstractEventLoop] = None
        self._mock_event_id: int = 1

    def set_event_loop(self, loop: asyncio.AbstractEventLoop) -> None:
        self.loop = loop

    async def connect_websocket(self, websocket: WebSocket) -> None:
        await websocket.accept()
        self.active_websockets.add(websocket)
        logger.info("WebSocket client connected. Active: %d", len(self.active_websockets))

        # Send existing recent history to newly connected client
        for ev in list(self.event_cache):
            try:
                await websocket.send_json(ev.model_dump())
            except Exception:
                break

    def disconnect_websocket(self, websocket: WebSocket) -> None:
        self.active_websockets.discard(websocket)
        logger.info("WebSocket client disconnected. Active: %d", len(self.active_websockets))

    def broadcast_event(self, event: EventResponse) -> None:
        self.event_cache.append(event)
        if self.loop is not None and not self.loop.is_closed():
            asyncio.run_coroutine_threadsafe(self._async_broadcast(event), self.loop)

    async def _async_broadcast(self, event: EventResponse) -> None:
        dead_sockets: List[WebSocket] = []
        payload = event.model_dump()
        for ws in self.active_websockets:
            try:
                await ws.send_json(payload)
            except Exception:
                dead_sockets.append(ws)

        for ws in dead_sockets:
            self.active_websockets.discard(ws)

    def get_recent_events(self, limit: int = 50) -> List[EventResponse]:
        events = list(self.event_cache)
        return events[-limit:]

    def push_mock_event(self, service_id: int, event_type: str, description: str, metric: int = 0) -> EventResponse:
        now_ns = int(time.time() * 1_000_000_000)
        ev = EventResponse(
            event_id=self._mock_event_id,
            service_id=service_id,
            event_type=event_type,
            timestamp_ns=now_ns,
            timestamp_ms=now_ns // 1_000_000,
            metric_val=metric,
            description=description,
        )
        self._mock_event_id += 1
        self.broadcast_event(ev)
        return ev

    def _worker_loop(self) -> None:
        logger.info("EventConsumer: background thread starting on %s", self.dev_path)

        while self.running:
            if not os.path.exists(self.dev_path):
                time.sleep(1.0)
                continue

            try:
                fd = os.open(self.dev_path, os.O_RDONLY | os.O_NONBLOCK)
            except OSError:
                time.sleep(1.0)
                continue

            poll_obj = select.poll()
            poll_obj.register(fd, select.POLLIN | select.POLLPRI)

            try:
                while self.running:
                    events = poll_obj.poll(500)
                    for polled_fd, ev_mask in events:
                        if ev_mask & (select.POLLIN | select.POLLPRI):
                            try:
                                data = os.read(fd, EVENT_SIZE)
                                if len(data) == EVENT_SIZE:
                                    (
                                        event_id,
                                        service_id,
                                        event_type_num,
                                        timestamp_ns,
                                        metric_val,
                                        desc_raw,
                                    ) = struct.unpack(EVENT_FMT, data)

                                    desc = desc_raw.decode("utf-8", errors="replace").rstrip("\x00")
                                    event_type_str = EVENT_TYPE_MAP.get(event_type_num, "UNKNOWN_EVENT")

                                    event_obj = EventResponse(
                                        event_id=event_id,
                                        service_id=service_id,
                                        event_type=event_type_str,
                                        timestamp_ns=timestamp_ns,
                                        timestamp_ms=timestamp_ns // 1_000_000,
                                        metric_val=metric_val,
                                        description=desc,
                                    )
                                    self.broadcast_event(event_obj)
                            except BlockingIOError:
                                pass
                            except OSError as exc:
                                logger.error("Event read error: %s", exc)
            finally:
                try:
                    os.close(fd)
                except OSError:
                    pass

        logger.info("EventConsumer: background thread terminated.")

    def start(self) -> None:
        if self.running:
            return
        self.running = True
        self.worker_thread = threading.Thread(target=self._worker_loop, daemon=True, name="kp-event-consumer")
        self.worker_thread.start()
        logger.info("EventConsumer started.")

    def stop(self) -> None:
        self.running = False
        if self.worker_thread and self.worker_thread.is_alive():
            self.worker_thread.join(timeout=2.0)
        logger.info("EventConsumer stopped.")
