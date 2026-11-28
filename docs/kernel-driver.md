# KernelPulse Linux Kernel Device Driver Internals

## 1. Overview
`kernelpulse.ko` is a character device driver implementing service liveness monitoring and threshold incident generation directly inside kernel space.

## 2. Character Device Registration
- **Major/Minor Allocation:** Dynamic allocation using `alloc_chrdev_region(&kp_dev_num, 0, 1, "kernelpulse")`.
- **Cdev Structure:** `struct cdev kp_cdev` registered with `cdev_add`.
- **Sysfs Node Creation:** Automatically creates class `/sys/class/kernelpulse` and device node `/dev/kernelpulse` with modern kernel compatibility (`class_create` across 6.x and legacy kernels).

## 3. File Operations Implemented
- `open()`: Tracks connecting user-space processes.
- `release()`: Cleans up file descriptor resources.
- `write()`: High-performance heartbeat channel. Supports 4-byte standard ID or 12-byte `struct kp_heartbeat` extended payload.
- `read()`: Retrieves incident events from the circular ring buffer. Supports blocking reads and `O_NONBLOCK` non-blocking mode.
- `poll()`: Integrates with `wait_queue_head_t event_wait_queue`. Sets `EPOLLIN | EPOLLRDNORM` when events are present, and `EPOLLOUT` for heartbeats.
- `unlocked_ioctl()`: Control plane for service management and telemetry queries.

## 4. Modular Monitoring Policies
Each service registers with a configurable `monitor_mask`:
- `KP_MON_HEARTBEAT (1 << 0)`: Verifies periodic heartbeat arrival within `timeout_ms`. If `now_jiffies - last_heartbeat_jiffies > timeout_jiffies`, transitions to `KP_STATE_FAILED` and emits `KP_EVENT_SERVICE_FAILED`.
- `KP_MON_METRIC_THRESHOLD (1 << 1)`: Monitors custom metric payload (e.g., queue size). If `last_metric > metric_threshold`, transitions alert state and emits `KP_EVENT_METRIC_EXCEEDED`.
- `KP_MON_STATUS_FLAGS (1 << 2)`: Directly processes client-reported status flags (`HEALTHY`, `DEGRADED`, `CRITICAL`).

## 5. Ring Buffer & Overflow Design
- **Capacity:** Fixed bounded capacity of 256 event structures.
- **Memory Safety:** Statically bounded in BSS segment; zero dynamic memory allocations during runtime event logging.
- **Overflow Protocol:** On saturation, advances `ring_tail` to overwrite the oldest event while incrementing `ring_overflow_count` to ensure freshness for monitoring consumers.
