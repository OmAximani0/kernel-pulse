export interface Service {
  service_id: number;
  name: string;
  timeout_ms: number;
  monitor_mask: number;
  metric_threshold: number;
  state: 'HEALTHY' | 'FAILED' | 'DEGRADED' | string;
  last_heartbeat_ms: number;
  reg_time_ms: number;
  heartbeat_count: number;
  incident_count: number;
  last_metric: number;
  status_flags: number;
}

export interface IncidentEvent {
  event_id: number;
  service_id: number;
  event_type: string;
  timestamp_ns: number;
  timestamp_ms: number;
  metric_val: number;
  description: string;
}

export interface DriverStats {
  registered_services: number;
  healthy_services: number;
  failed_services: number;
  degraded_services: number;
  total_heartbeats: number;
  total_incidents: number;
  total_events_emitted: number;
  ring_buffer_overflows: number;
}

export interface BufferInfo {
  capacity: number;
  count: number;
  head: number;
  tail: number;
  overflow_count: number;
}

export interface SystemHealth {
  status: string;
  driver_available: boolean;
  active_services: number;
  simulator_active: boolean;
}
