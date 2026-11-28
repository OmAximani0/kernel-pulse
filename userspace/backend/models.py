from typing import List, Optional
from pydantic import BaseModel, Field


class RegisterServiceRequest(BaseModel):
    name: str = Field(..., min_length=1, max_length=31)
    timeout_ms: int = Field(7000, ge=100)
    monitor_mask: int = Field(1, ge=1)
    metric_threshold: int = Field(0, ge=0)


class ServiceResponse(BaseModel):
    service_id: int
    name: str
    timeout_ms: int
    monitor_mask: int
    metric_threshold: int
    state: str
    last_heartbeat_ms: int
    reg_time_ms: int
    heartbeat_count: int
    incident_count: int
    last_metric: int
    status_flags: int


class EventResponse(BaseModel):
    event_id: int
    service_id: int
    event_type: str
    timestamp_ns: int
    timestamp_ms: int
    metric_val: int
    description: str


class DriverStatsResponse(BaseModel):
    registered_services: int
    healthy_services: int
    failed_services: int
    degraded_services: int
    total_heartbeats: int
    total_incidents: int
    total_events_emitted: int
    ring_buffer_overflows: int


class BufferInfoResponse(BaseModel):
    capacity: int
    count: int
    head: int
    tail: int
    overflow_count: int


class HealthResponse(BaseModel):
    status: str
    driver_available: bool
    active_services: int
    simulator_active: bool
