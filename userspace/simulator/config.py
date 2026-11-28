from dataclasses import dataclass, field
from typing import List

# Monitoring Policy Masks matching driver/include/kernelpulse_uapi.h
KP_MON_HEARTBEAT = 1 << 0
KP_MON_METRIC_THRESHOLD = 1 << 1
KP_MON_STATUS_FLAGS = 1 << 2

# Status Flags
KP_STATUS_HEALTHY = 0
KP_STATUS_DEGRADED = 1
KP_STATUS_CRITICAL = 2


@dataclass
class ServiceConfig:
    name: str
    interval_s: float
    timeout_ms: int = 7000
    monitor_mask: int = KP_MON_HEARTBEAT
    metric_threshold: int = 0
    initial_metric: int = 0


DEFAULT_SERVICES: List[ServiceConfig] = [
    ServiceConfig(
        name="API Service",
        interval_s=2.0,
        timeout_ms=7000,
        monitor_mask=KP_MON_HEARTBEAT,
        metric_threshold=0,
        initial_metric=0,
    ),
    ServiceConfig(
        name="Background Worker",
        interval_s=3.0,
        timeout_ms=7000,
        monitor_mask=KP_MON_HEARTBEAT,
        metric_threshold=0,
        initial_metric=0,
    ),
    ServiceConfig(
        name="Database Service",
        interval_s=4.0,
        timeout_ms=7000,
        monitor_mask=KP_MON_HEARTBEAT | KP_MON_METRIC_THRESHOLD,
        metric_threshold=50,
        initial_metric=12,
    ),
]
