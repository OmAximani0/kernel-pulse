# KernelPulse API & IOCTL Specification

## 1. IOCTL Reference

The driver character device `/dev/kernelpulse` uses magic number `'k'`.

### `KP_IOC_REGISTER_SERVICE`
- **Code:** `_IOWR('k', 0x01, struct kp_register_req)`
- **Request:**
  ```c
  struct kp_register_req {
      char name[32];
      uint32_t timeout_ms;
      uint32_t monitor_mask;
      uint32_t metric_threshold;
      uint32_t assigned_service_id; /* Output */
  };
  ```
- **Description:** Allocates a new service slot and returns unique `assigned_service_id`.

### `KP_IOC_UNREGISTER_SERVICE`
- **Code:** `_IOW('k', 0x02, uint32_t)`
- **Description:** Frees the designated service slot and stops monitoring.

### `KP_IOC_GET_SERVICE`
- **Code:** `_IOWR('k', 0x03, struct kp_service_info)`
- **Description:** Queries live state, last heartbeat elapsed time, heartbeat count, incident count, and metrics.

### `KP_IOC_SET_TIMEOUT`
- **Code:** `_IOW('k', 0x04, struct kp_timeout_req)`
- **Description:** Dynamically modifies heartbeat deadline timeout.

### `KP_IOC_HEARTBEAT`
- **Code:** `_IOW('k', 0x05, struct kp_heartbeat)`
- **Description:** Sends heartbeat ping with status and metric payload.

### `KP_IOC_GET_STATS`
- **Code:** `_IOR('k', 0x06, struct kp_stats)`
- **Description:** Retrieves driver global health counters and total incident counts.

### `KP_IOC_GET_BUFFER_INFO`
- **Code:** `_IOR('k', 0x07, struct kp_buffer_info)`
- **Description:** Retrieves ring buffer capacity, count, pointers, and overflow count.

---

## 2. REST API Endpoints

| Endpoint | Method | Description |
| :--- | :--- | :--- |
| `/api/health` | `GET` | Driver presence and simulator health |
| `/api/services` | `GET` | List all registered services |
| `/api/services/{id}` | `GET` | Query specific service status |
| `/api/services` | `POST` | Register a new monitored service |
| `/api/services/{id}/stop` | `POST` | Suspend heartbeat generation (simulate failure) |
| `/api/services/{id}/resume` | `POST` | Resume heartbeat generation (simulate recovery) |
| `/api/services/{id}/unregister` | `POST` | Unregister service |
| `/api/events` | `GET` | Query recent ring buffer incident events |
| `/api/stats` | `GET` | Driver aggregated telemetry |
| `/api/buffer` | `GET` | Ring buffer usage and overflow telemetry |

---

## 3. WebSocket Real-Time Stream

- **Endpoint:** `/ws/events`
- **Protocol:** JSON over WebSocket
- **Payload Schema:**
  ```json
  {
    "event_id": 14,
    "service_id": 2,
    "event_type": "SERVICE_FAILED",
    "timestamp_ns": 1732800000000000000,
    "timestamp_ms": 1732800000000,
    "metric_val": 0,
    "description": "Heartbeat missed: elapsed 7200ms > 7000ms"
  }
  ```
