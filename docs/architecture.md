# KernelPulse System Architecture

## 1. High-Level Architecture

KernelPulse implements a hybrid kernel/user-space service monitoring framework designed for high-availability system observability without user-space monitoring daemons computing health state.

```
+-----------------------------------------------------------------------------------------+
| Host OS (Windows 10/11 or Linux x86-64)                                                 |
| Web Browser connected to http://localhost:8000 (Forwarded NAT port)                     |
+--------------------------------------------|--------------------------------------------+
                                             | HTTP / WebSocket
                                             v
+-----------------------------------------------------------------------------------------+
| Guest VM: Ubuntu 24.04 LTS Noble (VirtualBox/Vagrant, 2048 MiB RAM, 1 vCPU)             |
|                                                                                         |
|   +---------------------------------------------------------------------------------+   |
|   | FastAPI Web Application (Port 8000)                                             |   |
|   |  - Serves static pre-compiled React Dashboard from frontend/dist                |   |
|   |  - RESTful API endpoints (/api/services, /api/events, /api/stats, /api/health)   |   |
|   |  - WebSocket Publisher (/ws/events) for sub-millisecond push notifications       |   |
|   +-------------------+-------------------------------------+-----------------------+   |
|                       |                                     ^                           |
|      Interactive REST | Control                             | Threadsafe Event Queue    |
|                       v                                     |                           |
|   +-------------------+------------------+      +-----------+-----------------------+   |
|   | Python Simulator (AsyncIO Tasks)     |      | Dedicated Event Consumer Worker   |   |
|   |  - API Service (2s interval)         |      |  - Dedicated background thread    |   |
|   |  - Worker Service (3s interval)      |      |  - Blocking poll() and read()     |   |
|   |  - DB Service (4s interval, metric)  |      +-------------------+---------------+   |
|   +-------------------+------------------+                          |                   |
|                       | write() heartbeats                           | read() events     |
|                       v                                              v                   |
|   ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~   |
|                    Character Device Interface: /dev/kernelpulse                         |
|   ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~   |
|                       |                                              ^                   |
|                       v                                              |                   |
|   +------------------------------------------------------------------+--------------+   |
|   | Linux Kernel Driver (kernelpulse.ko)                                             |   |
|   |                                                                                 |   |
|   |  +-------------------------------------+   +---------------------------------+  |   |
|   |  | Service Registry Table              |   | Circular Event Ring Buffer      |  |   |
|   |  |  - Max 64 services                  |   |  - Fixed 256 event capacity     |  |   |
|   |  |  - Mutex protected (registry_lock)  |   |  - Spinlock (buffer_lock)       |  |   |
|   |  |  - Stores state, jiffies, metrics   |   |  - Overwrite on overflow        |  |   |
|   |  +------------------+------------------+   +----------------+----------------+  |   |
|   |                     |                                       ^                   |   |
|   |                     v                                       |                   |   |
|   |  +----------------------------------------------------------+----------------+  |   |
|   |  | Modular Evaluation Engine & Workqueue                                     |  |   |
|   |  |  - High-resolution kernel timer (500ms period)                            |  |   |
|   |  |  - Deferred workqueue task (runs in process context, non-atomic)          |  |   |
|   |  |  - Evaluates KP_MON_HEARTBEAT, KP_MON_METRIC_THRESHOLD, KP_MON_STATUS     |  |   |
|   |  |  - Emits genuine kernel incident events to ring buffer & wakes wait queue |  |   |
|   |  +---------------------------------------------------------------------------+  |   |
|   +---------------------------------------------------------------------------------+   |
+-----------------------------------------------------------------------------------------+
```

## 2. Synchronization & Concurrency Model

### Registry Synchronization
- **Locking Primitive:** `struct mutex registry_lock`.
- **Scope:** Protects dynamic registration, unregistration, service state queries, and timeout updates.
- **Rationale:** Process-context operations (IOCTL and deferred workqueue functions) can safely sleep if needed during memory allocations or user copies.

### Ring Buffer Synchronization
- **Locking Primitive:** `spinlock_t buffer_lock`.
- **Scope:** Protects short insertions into the circular ring buffer (`kp_events_push`) and extractions (`kp_events_pop`).
- **Safety Invariant:** Never perform user-space copies (`copy_to_user`) while holding the spinlock. Event popping copies data to a stack temporary under the spinlock, releases the spinlock, and subsequently invokes `copy_to_user`.

### Timer and Workqueue Decoupling
- **Interrupt Context Safety:** The kernel timer callback (`kp_timer_callback`) executes in atomic interrupt context where sleeping, taking mutexes, or allocating memory is strictly forbidden.
- **Architecture:** The timer callback reschedules itself and calls `schedule_work(&kp_eval_work)`. The actual service timeout evaluation occurs inside `kp_eval_work_fn`, running in kernel process context where `registry_lock` mutex is safely acquired.
