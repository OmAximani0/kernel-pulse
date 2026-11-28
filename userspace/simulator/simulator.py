import asyncio
from dataclasses import dataclass
import fcntl
import logging
import os
import signal
import struct
import sys
from typing import Dict, List, Optional

from userspace.simulator.config import (
    DEFAULT_SERVICES,
    KP_MON_HEARTBEAT,
    KP_MON_METRIC_THRESHOLD,
    KP_MON_STATUS_FLAGS,
    KP_STATUS_CRITICAL,
    KP_STATUS_DEGRADED,
    KP_STATUS_HEALTHY,
    ServiceConfig,
)

# Logger configuration
logging.basicConfig(
    level=logging.INFO,
    format="[%(asctime)s] [%(levelname)s] [simulator] %(message)s",
    datefmt="%H:%M:%S",
)
logger = logging.getLogger("simulator")

# Device constants
KP_DEV_PATH = "/dev/kernelpulse"

# IOCTL Macro computation for x86_64 Linux:
# _IOC(dir, type, nr, size)
# dir: _IOC_NONE=0, _IOC_WRITE=1, _IOC_READ=2, _IOC_READ|_IOC_WRITE=3
# bit layout: dir:2 | size:14 | type:8 | nr:8
def _IOWR(type_char: str, nr: int, size: int) -> int:
    return (3 << 30) | (size << 16) | (ord(type_char) << 8) | nr


def _IOW(type_char: str, nr: int, size: int) -> int:
    return (1 << 30) | (size << 16) | (ord(type_char) << 8) | nr


# Binary Struct formats
# struct kp_register_req: char name[32], uint32_t timeout_ms, uint32_t monitor_mask, uint32_t metric_threshold, uint32_t assigned_service_id
REG_REQ_FMT = "=32sIIII"
REG_REQ_SIZE = struct.calcsize(REG_REQ_FMT)  # 48 bytes

# struct kp_heartbeat: uint32_t service_id, uint16_t status_flags, uint16_t reserved, uint32_t current_metric
HB_FMT = "=IHHI"
HB_SIZE = struct.calcsize(HB_FMT)  # 12 bytes

KP_IOC_REGISTER_SERVICE = _IOWR("k", 0x01, REG_REQ_SIZE)
KP_IOC_UNREGISTER_SERVICE = _IOW("k", 0x02, 4)
KP_IOC_HEARTBEAT = _IOW("k", 0x05, HB_SIZE)


@dataclass
class SimulatedService:
    config: ServiceConfig
    service_id: int = 0
    is_active: bool = False
    is_heartbeat_running: bool = True
    current_metric: int = 0
    current_status: int = KP_STATUS_HEALTHY
    heartbeats_sent: int = 0


class ServiceSimulator:
    def __init__(self, dev_path: str = KP_DEV_PATH, service_configs: Optional[List[ServiceConfig]] = None):
        self.dev_path = dev_path
        self.configs = service_configs or DEFAULT_SERVICES
        self.services: Dict[int, SimulatedService] = {}
        self.dev_fd: Optional[int] = None
        self.running: bool = False
        self.tasks: List[asyncio.Task] = []

    def open_device(self) -> bool:
        if not os.path.exists(self.dev_path):
            logger.warning("Device node %s does not exist. Running in mock/dry-run mode.", self.dev_path)
            return False

        try:
            self.dev_fd = os.open(self.dev_path, os.O_RDWR)
            logger.info("Successfully opened %s (fd=%d)", self.dev_path, self.dev_fd)
            return True
        except PermissionError:
            logger.warning("Permission denied opening %s. Running in mock/dry-run mode.", self.dev_path)
            return False
        except OSError as exc:
            logger.warning("Failed to open %s: %s. Running in mock/dry-run mode.", self.dev_path, exc)
            return False

    def close_device(self) -> None:
        if self.dev_fd is not None:
            try:
                os.close(self.dev_fd)
                logger.info("Closed device %s", self.dev_path)
            except OSError as exc:
                logger.error("Error closing device: %s", exc)
            finally:
                self.dev_fd = None

    def register_service(self, config: ServiceConfig) -> Optional[int]:
        if self.dev_fd is not None:
            name_bytes = config.name.encode("utf-8")[:31].ljust(32, b"\x00")
            payload = bytearray(
                struct.pack(
                    REG_REQ_FMT,
                    name_bytes,
                    config.timeout_ms,
                    config.monitor_mask,
                    config.metric_threshold,
                    0,
                )
            )
            try:
                fcntl.ioctl(self.dev_fd, KP_IOC_REGISTER_SERVICE, payload, True)
                _, _, _, _, assigned_id = struct.unpack(REG_REQ_FMT, payload)
                logger.info("Registered service '%s' -> assigned ID %d", config.name, assigned_id)
                return assigned_id
            except OSError as exc:
                logger.error("Failed to register service '%s': %s", config.name, exc)
                return None
        else:
            # Mock mode ID assignment
            mock_id = len(self.services) + 1
            logger.info("[MOCK] Registered service '%s' -> ID %d", config.name, mock_id)
            return mock_id

    def unregister_service(self, service_id: int) -> bool:
        if self.dev_fd is not None:
            payload = struct.pack("=I", service_id)
            try:
                fcntl.ioctl(self.dev_fd, KP_IOC_UNREGISTER_SERVICE, payload)
                logger.info("Unregistered service ID %d", service_id)
                return True
            except OSError as exc:
                logger.error("Failed to unregister service ID %d: %s", service_id, exc)
                return False
        else:
            logger.info("[MOCK] Unregistered service ID %d", service_id)
            return True

    def send_heartbeat(self, service: SimulatedService) -> bool:
        if self.dev_fd is not None:
            payload = struct.pack(
                HB_FMT,
                service.service_id,
                service.current_status,
                0,
                service.current_metric,
            )
            try:
                # Use write() to exercise driver character write pathway
                bytes_written = os.write(self.dev_fd, payload)
                if bytes_written == len(payload):
                    service.heartbeats_sent += 1
                    logger.debug(
                        "Heartbeat sent for '%s' (ID %d, metric=%d, sent=%d)",
                        service.config.name,
                        service.service_id,
                        service.current_metric,
                        service.heartbeats_sent,
                    )
                    return True
                return False
            except OSError as exc:
                logger.warning("Heartbeat write failed for '%s' (ID %d): %s", service.config.name, service.service_id, exc)
                return False
        else:
            service.heartbeats_sent += 1
            logger.debug("[MOCK] Heartbeat for '%s' (ID %d)", service.config.name, service.service_id)
            return True

    def stop_heartbeat(self, service_id: int) -> bool:
        svc = self.services.get(service_id)
        if svc:
            svc.is_heartbeat_running = False
            logger.warning("Stopped heartbeat generation for '%s' (ID %d) — awaiting kernel timeout detection", svc.config.name, service_id)
            return True
        return False

    def resume_heartbeat(self, service_id: int) -> bool:
        svc = self.services.get(service_id)
        if svc:
            svc.is_heartbeat_running = True
            logger.info("Resumed heartbeat generation for '%s' (ID %d) — kernel recovery expected", svc.config.name, service_id)
            return True
        return False

    def update_metric(self, service_id: int, metric_val: int) -> bool:
        svc = self.services.get(service_id)
        if svc:
            svc.current_metric = metric_val
            logger.info("Updated metric for '%s' (ID %d) to %d", svc.config.name, service_id, metric_val)
            return True
        return False

    async def _service_loop(self, service: SimulatedService) -> None:
        logger.info("Starting heartbeat task for '%s' (interval=%.1fs, timeout=%dms)",
                    service.config.name, service.config.interval_s, service.config.timeout_ms)
        try:
            while self.running:
                if service.is_heartbeat_running:
                    self.send_heartbeat(service)
                await asyncio.sleep(service.config.interval_s)
        except asyncio.CancelledError:
            logger.debug("Service loop for '%s' cancelled", service.config.name)

    async def start(self) -> None:
        self.running = True
        self.open_device()

        # Register all configured services
        for cfg in self.configs:
            sid = self.register_service(cfg)
            if sid is not None:
                sim_svc = SimulatedService(
                    config=cfg,
                    service_id=sid,
                    is_active=True,
                    is_heartbeat_running=True,
                    current_metric=cfg.initial_metric,
                )
                self.services[sid] = sim_svc
                task = asyncio.create_task(self._service_loop(sim_svc))
                self.tasks.append(task)

        logger.info("Simulator running with %d active service tasks.", len(self.services))

    async def stop(self) -> None:
        logger.info("Shutting down simulator...")
        self.running = False

        for task in self.tasks:
            task.cancel()
        await asyncio.gather(*self.tasks, return_exceptions=True)
        self.tasks.clear()

        # Unregister registered services
        for sid in list(self.services.keys()):
            self.unregister_service(sid)
        self.services.clear()

        self.close_device()
        logger.info("Simulator shutdown complete.")


async def main() -> None:
    simulator = ServiceSimulator()
    loop = asyncio.get_running_loop()

    stop_event = asyncio.Event()

    def signal_handler() -> None:
        logger.info("Shutdown signal received")
        stop_event.set()

    for sig in (signal.SIGINT, signal.SIGTERM):
        try:
            loop.add_signal_handler(sig, signal_handler)
        except NotImplementedError:
            pass

    await simulator.start()

    logger.info("Simulator running. Press Ctrl+C to terminate.")
    await stop_event.wait()
    await simulator.stop()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
