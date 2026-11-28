# KernelPulse — Master Staged Implementation Plan

> **Linux Kernel-Based Service Health Monitoring and Incident Notification System**  
> *Subject: Linux Device Drivers (22EC756)*

This document outlines the strict, phased engineering roadmap for implementing the **KernelPulse** project according to [PLAN.md](file:///home/om/projects/kernel-pulse/PLAN.md), updated to support **Modular Service Monitoring**.

---

## Architecture Blueprint

```
+-----------------------------------------------------------------------------------+
| Host Machine: Windows 10/11 / Linux x86-64 (Web Browser at http://localhost:8000) |
+------------------------------------------+----------------------------------------+
                                           | Port 8000 NAT
                                           v
+-----------------------------------------------------------------------------------+
| Guest VM: Ubuntu 24.04 LTS (Vagrant/VirtualBox Headless, 2 GB RAM, 1 vCPU)       |
|                                                                                   |
|  [ Frontend: Static Vite + React + TS App ]  <-- Served directly by FastAPI       |
|                                                                                   |
|  [ FastAPI Backend ] <---> [ WebSocket /ws/events ]                              |
|         |                                                                         |
|         |-- Dedicated Consumer Thread (blocking poll/read)                        |
|         |-- Control REST Endpoints (/api/services, /api/events, /api/stats)       |
|         |                                                                         |
|  [ Python Service Simulator ] (AsyncIO tasks for API, Worker, DB services)        |
|         |                                                                         |
|  [ User-Space C CLI ] (Direct diagnostic tool: kp-cli)                           |
|         |                                                                         |
|  =======|=======================================================================  |
|         | Device Node: /dev/kernelpulse (IOCTL, read, write, poll)                |
|  =======|=======================================================================  |
|         v                                                                         |
|  [ KernelPulse Driver (/dev/kernelpulse) ]                                        |
|    - Service Registry (Mutex protected, bounded table)                            |
|    - Modular Monitoring Engine:                                                   |
|        * Check 1: Heartbeat Deadline (KP_MON_HEARTBEAT)                           |
|        * Check 2: Metric Threshold (KP_MON_METRIC_THRESHOLD, e.g. queue depth)     |
|        * Check 3: Explicit Health State (KP_MON_STATUS_FLAGS)                     |
|    - Timeout & Evaluation Engine (kernel timer + deferred workqueue)              |
|    - Event Engine (Spinlock protected circular ring buffer + wait queue)          |
+-----------------------------------------------------------------------------------+
```

---

## Modular Monitoring Design Principle

Instead of treating every service as an identical binary heartbeat ping, KernelPulse provides **configurable monitoring modules**:

1. **Monitoring Policy Mask (`monitor_mask`)**:
   Services specify which checks they want the kernel to enforce:
   - `KP_MON_HEARTBEAT (1 << 0)`: Periodic deadline check (`(now - last_heartbeat) > timeout_ms`).
   - `KP_MON_METRIC_THRESHOLD (1 << 1)`: Metric limit check (`last_metric > metric_threshold`).
   - `KP_MON_STATUS_FLAGS (1 << 2)`: Direct status reporting (`KP_STATUS_HEALTHY`, `KP_STATUS_DEGRADED`, `KP_STATUS_CRITICAL`).

2. **Backward-Compatible Heartbeat Protocol**:
   - Writing 4 bytes (`uint32_t service_id`) $\rightarrow$ Standard heartbeat ping (100% backward compatible with original syllabus demo).
   - Writing `struct kp_heartbeat` (12 bytes) $\rightarrow$ Extended heartbeat providing `service_id`, `status_flags`, and `current_metric`.

---

## Phase Roadmap & Stage Breakdown

### Stage 1: VM Provisioning & Repository Setup
- **Status:** `COMPLETED` (Commit: `5e06423`)
- **Key Deliverables:**
  - `Vagrantfile` with `compact`, `balanced`, and `expanded` resource profiles.
  - `scripts/provision.sh` automated, idempotent provisioning.
  - `.gitattributes` for LF line-ending consistency across Windows and Linux hosts.
  - `.gitignore` for kernel objects, C builds, Python venvs, and Node outputs.
  - Project directory skeletons and `docs/vm-setup.md`.

---

### Stage 2: Modular Kernel UAPI Definition & Driver Skeleton
- **Goals:**
  - Define modular user/kernel boundary structures, policy bitmasks, and IOCTL commands.
  - Scaffold character device driver skeleton with clean registration and teardown.
- **Files to Create:**
  - `driver/include/kernelpulse_uapi.h`:
    - Fixed-width UAPI types (`uint32_t`, `uint64_t`).
    - Service states: `KP_STATE_HEALTHY (0)`, `KP_STATE_FAILED (1)`, `KP_STATE_DEGRADED (2)`.
    - Monitoring policy mask:
      - `KP_MON_HEARTBEAT        (1 << 0)`
      - `KP_MON_METRIC_THRESHOLD (1 << 1)`
      - `KP_MON_STATUS_FLAGS     (1 << 2)`
    - Event types:
      - `KP_EVENT_SERVICE_REGISTERED`
      - `KP_EVENT_SERVICE_UNREGISTERED`
      - `KP_EVENT_HEARTBEAT_MISSED`
      - `KP_EVENT_METRIC_EXCEEDED`
      - `KP_EVENT_SERVICE_DEGRADED`
      - `KP_EVENT_SERVICE_FAILED`
      - `KP_EVENT_SERVICE_RECOVERED`
    - Structures:
      - `struct kp_register_req`: `name`, `timeout_ms`, `monitor_mask`, `metric_threshold`, `assigned_service_id`.
      - `struct kp_heartbeat`: `service_id`, `status_flags`, `reserved`, `current_metric`.
      - `struct kp_service_info`: full state, last heartbeat, counts, current metric, active policies.
      - `struct kp_event`: event id, service id, event type, monotonic timestamp, metric value, description.
      - `struct kp_stats`: global driver counters.
      - `struct kp_buffer_info`: ring buffer head, tail, capacity, overflow count.
    - IOCTL definitions:
      - `KP_IOC_REGISTER_SERVICE   _IOWR('k', 0x01, struct kp_register_req)`
      - `KP_IOC_UNREGISTER_SERVICE _IOW('k', 0x02, uint32_t)`
      - `KP_IOC_GET_SERVICE        _IOWR('k', 0x03, struct kp_service_info)`
      - `KP_IOC_SET_TIMEOUT        _IOW('k', 0x04, struct kp_timeout_req)`
      - `KP_IOC_HEARTBEAT          _IOW('k', 0x05, struct kp_heartbeat)`
      - `KP_IOC_GET_STATS          _IOR('k', 0x06, struct kp_stats)`
      - `KP_IOC_GET_BUFFER_INFO    _IOR('k', 0x07, struct kp_buffer_info)`
  - `driver/kernelpulse_main.c`:
    - `module_init` and `module_exit`.
    - Device allocation via `alloc_chrdev_region`.
    - File operations structure (`open`, `release`, `unlocked_ioctl`, `read`, `write`, `poll`).
    - Device class creation (`class_create`, `device_create`) generating `/dev/kernelpulse`.
  - `driver/Makefile`:
    - Out-of-tree Kbuild Makefile targeting `/lib/modules/$(shell uname -r)/build`.
- **Quality Gate / Verification:**
  - Run `make -C driver` $\rightarrow$ generates `kernelpulse.ko`.
  - `sudo insmod kernelpulse.ko` $\rightarrow$ verifies `dmesg`, confirms `/dev/kernelpulse` device node created with permissions.
  - `sudo rmmod kernelpulse` $\rightarrow$ cleanly unloads without memory leaks or dangling device nodes.

---

### Stage 3: Service Registry & Modular Evaluation Engine
- **Goals:**
  - Implement dynamic service registration, modular policy checks, and kernel timer timeout detection.
- **Files to Create:**
  - `driver/kernelpulse_service.h` & `driver/kernelpulse_service.c`:
    - Internal representation: `struct kp_service_entry`.
    - Service list / table guarded by `struct mutex registry_lock`.
    - Bounded maximum services (e.g., 64) preventing memory exhaustion.
    - Heartbeat submission via `write()` (supporting 4-byte ID or 12-byte `struct kp_heartbeat`) and IOCTL.
    - High-resolution kernel timer (`struct timer_list`) running periodically (every 500ms).
    - Deferred workqueue task (`struct work_struct`) scheduled by the timer callback.
    - Modular evaluation pipeline per service:
      1. If `KP_MON_HEARTBEAT`: Check `(now - last_heartbeat) > timeout_ms`.
      2. If `KP_MON_METRIC_THRESHOLD`: Check `last_metric > metric_threshold`.
      3. If `KP_MON_STATUS_FLAGS`: Check explicit status.
    - Incident emission & state management:
      - State transition: `HEALTHY` $\leftrightarrow$ `FAILED` / `DEGRADED`.
      - Duplicate incident suppression while a service remains in an alert state.
- **Quality Gate / Verification:**
  - Register a service with `KP_MON_HEARTBEAT` $\rightarrow$ timeouts trigger `KP_EVENT_HEARTBEAT_MISSED`.
  - Register a service with `KP_MON_METRIC_THRESHOLD` (e.g. threshold = 100) $\rightarrow$ sending metric = 150 triggers `KP_EVENT_METRIC_EXCEEDED`.
  - Verify zero sleeping in timer callback and proper lock isolation.

---

### Stage 4: Bounded Event Ring Buffer & Wait Queue Subsystem
- **Goals:**
  - Implement a thread-safe, circular event ring buffer and event streaming interface.
- **Files to Create:**
  - `driver/kernelpulse_events.h` & `driver/kernelpulse_events.c`:
    - Bounded ring buffer (e.g., 256 events).
    - Protected by `spinlock_t buffer_lock`.
    - Overflow counter tracking dropped events when the buffer is full.
    - Wait queue (`wait_queue_head_t event_wait_queue`) for waking sleeping readers.
    - Integration with `read()`: copies event records to user space via `copy_to_user()`.
    - Integration with `poll()`: sets `POLLIN | POLLRDNORM` when events are pending.
- **Quality Gate / Verification:**
  - Reader process blocks on `/dev/kernelpulse`.
  - Triggering a failure event immediately unblocks reader and yields valid `struct kp_event`.
  - Filling buffer beyond capacity increments overflow counter without kernel panic.

---

### Stage 5: User-Space C CLI Diagnostic Utility
- **Goals:**
  - Build a standalone C CLI utility (`kp-cli`) for full control, diagnostics, and testing modular policies.
- **Files to Create:**
  - `userspace/cli/kernelpulse_cli.c`:
    - Subcommands:
      - `register <name> <timeout_ms> [--policy <mask|flags>] [--threshold <val>]`
      - `unregister <service_id>`
      - `heartbeat <service_id> [metric] [status]`
      - `list` (fetches all registered services and active policies)
      - `get <service_id>`
      - `set-timeout <service_id> <timeout_ms>`
      - `stats` (driver global statistics and buffer metrics)
      - `listen` (stream live events using `poll()` and `read()`)
  - `userspace/cli/Makefile`: compiles `kp-cli` with `-Wall -Wextra -O2`.
- **Quality Gate / Verification:**
  - Execute end-to-end registration with custom policies, heartbeats with metrics, and event streaming via CLI.

---

### Stage 6: Python Service Simulator
- **Goals:**
  - Provide an asynchronous background simulator demonstrating both standard heartbeats and modular metric reporting.
- **Files to Create:**
  - `userspace/simulator/config.py`: Service configuration definitions.
  - `userspace/simulator/simulator.py`:
    - Single process using `asyncio`.
    - Simulated services:
      1. **API Service**: Heartbeat every 2.0s (Policy: `KP_MON_HEARTBEAT`, timeout 7.0s).
      2. **Background Worker**: Heartbeat every 3.0s (Policy: `KP_MON_HEARTBEAT`, timeout 7.0s).
      3. **Database Service**: Heartbeat every 4.0s (Policy: `KP_MON_HEARTBEAT | KP_MON_METRIC_THRESHOLD`, reports queue size).
    - Asynchronous control API to stop/resume heartbeats and inject simulated metric spikes.
    - Direct communication with `/dev/kernelpulse` via `ioctl()`/`os.write()`.
- **Quality Gate / Verification:**
  - Run simulator $\rightarrow$ verifies services registered with respective monitoring policies.
  - Stop Worker heartbeat $\rightarrow$ driver detects missed heartbeat after 7s.
  - Inject metric spike $\rightarrow$ driver detects metric threshold exceeded incident.

---

### Stage 7: FastAPI Backend & Real-Time Event Consumer
- **Goals:**
  - Expose RESTful management APIs and real-time WebSocket event streaming.
- **Files to Create:**
  - `userspace/backend/driver_client.py`: Python wrapper around `/dev/kernelpulse` IOCTLs and file operations.
  - `userspace/backend/event_consumer.py`: Dedicated background thread/task reading events from the driver and publishing to connected WebSockets.
  - `userspace/backend/models.py`: Pydantic request/response schemas.
  - `userspace/backend/main.py`:
    - REST Endpoints:
      - `GET /api/health`
      - `GET /api/services`
      - `GET /api/services/{id}`
      - `POST /api/services` (supports custom `monitor_mask` and `metric_threshold`)
      - `POST /api/services/{id}/stop`
      - `POST /api/services/{id}/resume`
      - `POST /api/services/{id}/unregister`
      - `GET /api/events`
      - `GET /api/stats`
    - WebSocket Endpoint:
      - `/ws/events`
    - Static file serving mounting `frontend/dist` at `/`.
- **Quality Gate / Verification:**
  - `curl http://localhost:8000/api/services` returns live services with active monitoring policies.
  - WebSocket client connects and receives real-time failure/recovery notifications.

---

### Stage 8: React Web Dashboard
- **Goals:**
  - Build a responsive, low-resource single-page dashboard displaying modular monitoring dimensions.
- **Files to Create:**
  - `frontend/package.json`, `frontend/vite.config.ts`, `frontend/tsconfig.json`.
  - `frontend/src/`:
    - **Overview**: System health banner, active counts, driver status.
    - **Service Monitoring**: Cards/table displaying live status (`HEALTHY`/`FAILED`/`DEGRADED`), active monitoring policy badges (e.g., `Heartbeat`, `Queue Limit`), current metrics, and interactive **Stop Heartbeat** / **Resume Heartbeat** buttons.
    - **Incident Timeline**: Chronological log of kernel events (failure, metric exceeded, recovery, registration) with timestamps.
    - **Analytics**: Detection delay, event latency, and buffer health.
    - **Configuration**: Service registration modal with configurable monitoring checkboxes and threshold inputs.
  - Build script packaging static bundle into `frontend/dist`.
- **Quality Gate / Verification:**
  - `npm run build` succeeds inside VM.
  - Open `http://localhost:8000` $\rightarrow$ displays live cards, monitoring policy badges, and updates dynamically via WebSocket.

---

### Stage 9: Root Build Automation & Demonstration Script
- **Goals:**
  - Provide a single unified `Makefile` and automated demo workflow.
- **Files to Create:**
  - `Makefile`:
    - `make build`: Compiles kernel driver, C CLI, backend dependencies, and frontend assets.
    - `make load`: Inserts kernel module and creates device node.
    - `make unload`: Safely removes kernel module.
    - `make status`: Checks driver state, service list, and running backend.
    - `make run`: Starts FastAPI backend serving the web dashboard.
    - `make demo`: Runs the automated 11-step demonstration scenario.
    - `make stop`: Stops backend and simulator.
    - `make test`: Runs test suite.
    - `make stress`: Executes high-throughput benchmark.
    - `make clean`: Cleans all build artifacts.
  - `scripts/demo.sh`: Orchestrates the 11-step evaluation sequence defined in PLAN.md Section 13.
- **Quality Gate / Verification:**
  - `make clean && make build && make load && make demo` executes smoothly from start to finish.

---

### Stage 10: Testing Suite, Stress Profiling, & Master Documentation
- **Goals:**
  - Implement full functional/integration test suite, record real performance metrics, and finalize documentation.
- **Files to Create:**
  - `tests/test_driver.py` / `tests/test_driver.c`: Driver unit and lifecycle tests.
  - `tests/test_api.py`: Backend and WebSocket integration tests.
  - `tests/test_stress.py`: Configurable multi-service stress testing measuring throughput, detection delay, recovery delay, and memory/CPU utilization.
  - `docs/architecture.md`: Full architectural and synchronization diagram.
  - `docs/kernel-driver.md`: Driver internals, locking schemes, timer/workqueue rationale, and modular check dispatch.
  - `docs/api.md`: REST, WebSocket, and UAPI IOCTL specifications.
  - `docs/testing.md`: Verification procedures and recorded benchmark results.
  - `docs/demo-guide.md`: Step-by-step evaluator walk-through for the 20-mark assessment.
- **Quality Gate / Verification:**
  - All automated tests pass inside guest VM.
  - Genuine performance benchmarks captured and documented without fabrication.

---

## Coding Standards & Architectural Invariants

1. **Host-Guest Boundary**: All compilation and driver loading occur inside the guest VM; the host only interfaces via browser at `http://localhost:8000` and `vagrant ssh`.
2. **Import Discipline**: In all Python code, all imports **MUST** remain at the top of the file without inline imports unless breaking circular dependencies.
3. **Kernel Safety**:
   - Zero sleeping operations in atomic contexts (timer callback delegates to workqueue).
   - Strict lock ordering (never hold spinlock while taking mutex or copying to user).
   - Bounds validation on all user copies (`copy_from_user`, `copy_to_user`).
4. **Git Protocol**: Use conventional commits (`feat:`, `fix:`, `chore:`, `docs:`, `test:`, `refactor:`), and always confirm with the user before committing.
