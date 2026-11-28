import fcntl
import logging
import os
import struct
import time
from typing import Dict, List, Optional, Tuple

from userspace.backend.models import (
    BufferInfoResponse,
    DriverStatsResponse,
    EventResponse,
    RegisterServiceRequest,
    ServiceResponse,
)

logger = logging.getLogger("kernelpulse.client")

KP_DEV_PATH = "/dev/kernelpulse"

# Binary struct formats
# struct kp_register_req: name[32], timeout_ms, monitor_mask, metric_threshold, assigned_service_id
REG_REQ_FMT = "=32sIIII"
REG_REQ_SIZE = struct.calcsize(REG_REQ_FMT)

# struct kp_timeout_req: service_id, timeout_ms
TIMEOUT_REQ_FMT = "=II"
TIMEOUT_REQ_SIZE = struct.calcsize(TIMEOUT_REQ_FMT)

# struct kp_service_info: service_id, name[32], timeout_ms, monitor_mask, metric_threshold, state,
#                         [4x pad for uint64_t alignment], last_heartbeat_ms (Q), reg_time_ms (Q),
#                         heartbeat_count, incident_count, last_metric, status_flags (H), reserved (H)
SVC_INFO_FMT = "=I32sIIII4xQQIIIHH"
SVC_INFO_SIZE = struct.calcsize(SVC_INFO_FMT)

# struct kp_stats: registered, healthy, failed, degraded, heartbeats (Q), incidents (Q), emitted (Q), overflows (Q)
STATS_FMT = "=IIIIQQQQ"
STATS_SIZE = struct.calcsize(STATS_FMT)

# struct kp_buffer_info: capacity, count, head, tail, overflow_count (Q)
BUFFER_FMT = "=IIIIQ"
BUFFER_SIZE = struct.calcsize(BUFFER_FMT)

# struct kp_event: event_id (Q), service_id, event_type, timestamp_ns (Q), metric_val, description[64], [4x pad]
EVENT_FMT = "=QIIQI64s4x"
EVENT_SIZE = struct.calcsize(EVENT_FMT)


def _IOWR(type_char: str, nr: int, size: int) -> int:
    return (3 << 30) | (size << 16) | (ord(type_char) << 8) | nr


def _IOW(type_char: str, nr: int, size: int) -> int:
    return (1 << 30) | (size << 16) | (ord(type_char) << 8) | nr


def _IOR(type_char: str, nr: int, size: int) -> int:
    return (2 << 30) | (size << 16) | (ord(type_char) << 8) | nr


KP_IOC_REGISTER_SERVICE = _IOWR("k", 0x01, REG_REQ_SIZE)
KP_IOC_UNREGISTER_SERVICE = _IOW("k", 0x02, 4)
KP_IOC_GET_SERVICE = _IOWR("k", 0x03, SVC_INFO_SIZE)
KP_IOC_SET_TIMEOUT = _IOW("k", 0x04, TIMEOUT_REQ_SIZE)
KP_IOC_GET_STATS = _IOR("k", 0x06, STATS_SIZE)
KP_IOC_GET_BUFFER_INFO = _IOR("k", 0x07, BUFFER_SIZE)

STATE_MAP = {0: "HEALTHY", 1: "FAILED", 2: "DEGRADED"}
EVENT_TYPE_MAP = {
    1: "SERVICE_REGISTERED",
    2: "SERVICE_UNREGISTERED",
    3: "HEARTBEAT_MISSED",
    4: "METRIC_EXCEEDED",
    5: "SERVICE_DEGRADED",
    6: "SERVICE_FAILED",
    7: "SERVICE_RECOVERED",
}


class KernelPulseClient:
    def __init__(self, dev_path: str = KP_DEV_PATH):
        self.dev_path = dev_path
        self.dev_fd: Optional[int] = None
        self._mock_services: Dict[int, ServiceResponse] = {}
        self._mock_id_counter: int = 1

    def is_driver_available(self) -> bool:
        if os.path.exists(self.dev_path):
            try:
                fd = os.open(self.dev_path, os.O_RDWR)
                os.close(fd)
                return True
            except OSError:
                return False
        return False

    def open(self) -> bool:
        if self.dev_fd is not None:
            return True
        try:
            self.dev_fd = os.open(self.dev_path, os.O_RDWR)
            logger.info("KernelPulseClient: opened %s (fd=%d)", self.dev_path, self.dev_fd)
            return True
        except OSError as exc:
            logger.debug("KernelPulseClient: cannot open %s (%s). Using mock mode.", self.dev_path, exc)
            self.dev_fd = None
            return False

    def close(self) -> None:
        if self.dev_fd is not None:
            try:
                os.close(self.dev_fd)
            except OSError:
                pass
            self.dev_fd = None

    def register_service(self, req: RegisterServiceRequest) -> Optional[int]:
        if self.open() and self.dev_fd is not None:
            name_bytes = req.name.encode("utf-8")[:31].ljust(32, b"\x00")
            payload = bytearray(
                struct.pack(
                    REG_REQ_FMT,
                    name_bytes,
                    req.timeout_ms,
                    req.monitor_mask,
                    req.metric_threshold,
                    0,
                )
            )
            try:
                fcntl.ioctl(self.dev_fd, KP_IOC_REGISTER_SERVICE, payload, True)
                _, _, _, _, assigned_id = struct.unpack(REG_REQ_FMT, payload)
                return assigned_id
            except OSError as exc:
                logger.error("register_service ioctl error: %s", exc)
                return None
        else:
            sid = self._mock_id_counter
            self._mock_id_counter += 1
            now_ms = int(time.time() * 1000)
            self._mock_services[sid] = ServiceResponse(
                service_id=sid,
                name=req.name,
                timeout_ms=req.timeout_ms,
                monitor_mask=req.monitor_mask,
                metric_threshold=req.metric_threshold,
                state="HEALTHY",
                last_heartbeat_ms=0,
                reg_time_ms=now_ms,
                heartbeat_count=0,
                incident_count=0,
                last_metric=0,
                status_flags=0,
            )
            return sid

    def unregister_service(self, service_id: int) -> bool:
        if self.open() and self.dev_fd is not None:
            payload = struct.pack("=I", service_id)
            try:
                fcntl.ioctl(self.dev_fd, KP_IOC_UNREGISTER_SERVICE, payload)
                return True
            except OSError as exc:
                logger.error("unregister_service ioctl error: %s", exc)
                return False
        else:
            return self._mock_services.pop(service_id, None) is not None

    def get_service(self, service_id: int) -> Optional[ServiceResponse]:
        if self.open() and self.dev_fd is not None:
            payload = bytearray(SVC_INFO_SIZE)
            struct.pack_into("=I", payload, 0, service_id)
            try:
                fcntl.ioctl(self.dev_fd, KP_IOC_GET_SERVICE, payload, True)
                (
                    sid,
                    name_raw,
                    timeout_ms,
                    monitor_mask,
                    metric_threshold,
                    state_code,
                    last_hb_ms,
                    reg_time_ms,
                    hb_count,
                    inc_count,
                    last_metric,
                    status_flags,
                    _,
                ) = struct.unpack(SVC_INFO_FMT, payload)

                name = name_raw.decode("utf-8", errors="replace").rstrip("\x00")
                return ServiceResponse(
                    service_id=sid,
                    name=name,
                    timeout_ms=timeout_ms,
                    monitor_mask=monitor_mask,
                    metric_threshold=metric_threshold,
                    state=STATE_MAP.get(state_code, "UNKNOWN"),
                    last_heartbeat_ms=last_hb_ms,
                    reg_time_ms=reg_time_ms,
                    heartbeat_count=hb_count,
                    incident_count=inc_count,
                    last_metric=last_metric,
                    status_flags=status_flags,
                )
            except OSError as exc:
                logger.debug("get_service error for ID %d: %s", service_id, exc)
                return None
        else:
            return self._mock_services.get(service_id)

    def list_services(self) -> List[ServiceResponse]:
        # Probe IDs 1 through 64
        results: List[ServiceResponse] = []
        if self.open() and self.dev_fd is not None:
            for sid in range(1, 65):
                svc = self.get_service(sid)
                if svc is not None:
                    results.append(svc)
            return results
        else:
            return list(self._mock_services.values())

    def get_stats(self) -> DriverStatsResponse:
        if self.open() and self.dev_fd is not None:
            payload = bytearray(STATS_SIZE)
            try:
                fcntl.ioctl(self.dev_fd, KP_IOC_GET_STATS, payload, True)
                (
                    registered,
                    healthy,
                    failed,
                    degraded,
                    heartbeats,
                    incidents,
                    emitted,
                    overflows,
                ) = struct.unpack(STATS_FMT, payload)
                return DriverStatsResponse(
                    registered_services=registered,
                    healthy_services=healthy,
                    failed_services=failed,
                    degraded_services=degraded,
                    total_heartbeats=heartbeats,
                    total_incidents=incidents,
                    total_events_emitted=emitted,
                    ring_buffer_overflows=overflows,
                )
            except OSError as exc:
                logger.error("get_stats ioctl error: %s", exc)

        # Mock stats
        svcs = list(self._mock_services.values())
        return DriverStatsResponse(
            registered_services=len(svcs),
            healthy_services=sum(1 for s in svcs if s.state == "HEALTHY"),
            failed_services=sum(1 for s in svcs if s.state == "FAILED"),
            degraded_services=sum(1 for s in svcs if s.state == "DEGRADED"),
            total_heartbeats=sum(s.heartbeat_count for s in svcs),
            total_incidents=sum(s.incident_count for s in svcs),
            total_events_emitted=0,
            ring_buffer_overflows=0,
        )

    def get_buffer_info(self) -> BufferInfoResponse:
        if self.open() and self.dev_fd is not None:
            payload = bytearray(BUFFER_SIZE)
            try:
                fcntl.ioctl(self.dev_fd, KP_IOC_GET_BUFFER_INFO, payload, True)
                capacity, count, head, tail, overflow_count = struct.unpack(BUFFER_FMT, payload)
                return BufferInfoResponse(
                    capacity=capacity,
                    count=count,
                    head=head,
                    tail=tail,
                    overflow_count=overflow_count,
                )
            except OSError as exc:
                logger.error("get_buffer_info ioctl error: %s", exc)

        return BufferInfoResponse(
            capacity=256,
            count=0,
            head=0,
            tail=0,
            overflow_count=0,
        )
