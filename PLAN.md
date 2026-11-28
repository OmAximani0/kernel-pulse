# KernelPulse — Master Project Implementation Plan

## Project Title

KernelPulse: Linux Kernel-Based Service Health Monitoring and Incident Notification System.

**Subject:** Linux Device Drivers (22EC756)

**Project Type:** Software-only Linux kernel device driver project.

**Target Evaluation:** 20 marks.

---

## 1. Primary Objective

Build a complete Linux kernel-based service monitoring system that detects missed application heartbeats, generates failure and recovery events, and displays the results through a real-time web dashboard.

The project must run in an isolated Ubuntu virtual machine managed through Vagrant and VirtualBox.

It must support both Windows and Linux host operating systems.

The project must also be optimized for low-resource hardware, particularly an 8 GB RAM laptop with a dual-core Intel processor.

## 2. Mandatory Architecture

### Host environment

Supported:

- Windows 10/11 x86-64
- Linux x86-64

Host dependencies:

- Oracle VirtualBox
- HashiCorp Vagrant

No host-side GCC, Python, Node.js or Linux kernel headers should be required.

The host only needs to run Vagrant and VirtualBox and open the dashboard in a browser.

### Guest environment

- Ubuntu Server 24.04 LTS
- x86-64
- Headless
- VirtualBox provider
- Project mounted at /workspace

Default resources:

- RAM: 2048 MiB
- CPU: 1 vCPU
- Virtual disk: 20 GB
- Network: NAT
- Port forwarding: guest 8000 to host 8000

Provide configurable profiles:

Compact:
- 1536 MiB RAM
- 1 vCPU

Balanced:
- 2048 MiB RAM
- 1 vCPU

Expanded:
- 3072 MiB RAM
- 2 vCPU

Balanced must be the default.

Avoid running a guest desktop environment.

## 3. Resource Optimization Requirements

The project must be able to run on a machine with 8 GB RAM.

Mandatory constraints:

- No Docker or Kubernetes.
- No database server.
- No Redis.
- No separate frontend runtime in normal demo mode.
- No unnecessary background processes.
- No guest browser.
- No guest desktop environment.
- One Python service simulator process managing multiple services.
- One FastAPI backend.
- One kernel event consumer.
- Production frontend built into static assets.
- FastAPI serves the static frontend.
- Keep dependencies minimal.

Do not build the frontend and run stress tests simultaneously on the compact profile.

The provisioning script must avoid installing unnecessary packages.

## 4. Virtual Machine Provisioning

Create a root-level Vagrantfile.

Use the Ubuntu Noble 64-bit VirtualBox box.

Support:

- VirtualBox provider.
- Headless startup.
- Configurable RAM and CPU.
- Project shared folder.
- Localhost-only forwarded port 8000.
- Automated provisioning.
- Idempotent provisioning.

Create:

scripts/provision.sh

The provisioning script must:

1. Update package metadata.
2. Install required build tools.
3. Install matching Linux kernel headers.
4. Install Python.
5. Install Node.js and npm.
6. Install Make and GCC.
7. Create the application environment.
8. Prepare the project workspace.
9. Verify dependencies.

Do not hardcode the host kernel version.

Use uname -r to identify the running guest kernel and install matching headers.

Document VirtualBox and Vagrant prerequisites for Windows and Linux.

The project must not require a particular host Linux distribution.

## 5. Kernel Module

Implement the KernelPulse Linux character device driver in C.

Device:

/dev/kernelpulse

Responsibilities:

- Service registration.
- Service unregistration.
- Heartbeat handling.
- Service state management.
- Timeout detection.
- Incident generation.
- Event buffering.
- User-space event delivery.

Implement:

- open()
- release()
- read()
- write()
- unlocked_ioctl()
- poll()

Use appropriate Linux kernel APIs for the selected guest kernel.

### Service states

HEALTHY and FAILED.

Transitions:

HEALTHY -> FAILED when heartbeat timeout expires.

FAILED -> HEALTHY when a valid heartbeat arrives.

Unregistration must be a separate operation.

Do not generate repeated failure events while a service remains FAILED.

### Kernel data structures

Maintain service records containing:

- Service ID.
- Service name.
- Timeout.
- Last heartbeat.
- Registration time.
- Health state.
- Heartbeat count.
- Incident count.

Maintain events containing:

- Event ID.
- Service ID.
- Event type.
- Monotonic timestamp.
- Event description.

### Kernel mechanisms

Use:

- Character device registration.
- kmalloc for bounded memory allocations.
- Kernel timer for timeout scheduling.
- Workqueue for deferred timeout checks.
- Mutex for service registry synchronization.
- Spinlock for short event-buffer critical sections.
- Wait queue for blocking event readers.
- poll() for readiness notifications.

The timer callback must not sleep.

Do not hold spinlocks while performing potentially sleeping operations.

Use proper lock ordering and safe teardown.

Implement a bounded event ring buffer with an overflow counter.

Use appropriate user-space memory-copy APIs and validate all inputs.

## 6. Kernel UAPI

Create:

driver/include/kernelpulse_uapi.h

Define fixed-width structures and IOCTL operations.

Required IOCTLs:

- KP_IOC_REGISTER_SERVICE
- KP_IOC_UNREGISTER_SERVICE
- KP_IOC_GET_SERVICE
- KP_IOC_SET_TIMEOUT
- KP_IOC_GET_STATS
- KP_IOC_GET_BUFFER_INFO

Use _IOW, _IOR and _IOWR correctly.

Validate user-supplied data.

Do not expose kernel pointers.

Keep the UAPI independent of internal kernel structures.

Define a clear event-stream ownership model so multiple readers do not accidentally consume each other's events.

## 7. User-Space C Client

Create:

userspace/cli/

Implement commands for:

- Registering services.
- Unregistering services.
- Sending heartbeats.
- Reading events.
- Getting service status.
- Configuring timeout.
- Displaying driver statistics.

The CLI must communicate with the actual kernel device.

It must not simulate driver behavior.

## 8. Python Service Simulator

Create:

userspace/simulator/

Use one Python process with independent asynchronous service tasks.

Initial simulated services:

API Service:
- Heartbeat every 2 seconds.

Background Worker:
- Heartbeat every 3 seconds.

Database Service:
- Heartbeat every 4 seconds.

Default timeout:
- 7 seconds.

Allow configuration.

Implement:

- Register.
- Start heartbeat.
- Stop heartbeat.
- Resume heartbeat.
- Unregister.
- Simulate failure.

Stopping a heartbeat must not unregister the service.

The kernel must be responsible for detecting the failure.

## 9. FastAPI Backend

Create:

userspace/backend/

Responsibilities:

- Communicate with /dev/kernelpulse.
- Register services.
- Control simulator tasks.
- Read kernel events.
- Retrieve service state.
- Expose REST endpoints.
- Publish WebSocket updates.
- Serve static frontend assets.

Use one dedicated event-consumer worker.

Do not independently calculate service failure state in Python.

The kernel driver is the source of truth.

REST endpoints:

GET /api/health

GET /api/services

GET /api/services/{id}

POST /api/services

POST /api/services/{id}/stop

POST /api/services/{id}/resume

POST /api/services/{id}/unregister

GET /api/events

GET /api/stats

WebSocket:

/ws/events

Implement appropriate error handling when the driver is unavailable.

## 10. React Dashboard

Create:

frontend/

Technology:

- React
- TypeScript
- Vite
- Lightweight charting library

Build the following sections:

1. Overview.
2. Service Monitoring.
3. Incident Timeline.
4. Analytics.
5. Configuration.

Display:

- Registered services.
- Healthy services.
- Failed services.
- Heartbeat counters.
- Last heartbeat.
- Timeout.
- Failure events.
- Recovery events.
- Event history.
- CPU and memory information where available.

Provide interactive Stop Heartbeat and Resume Heartbeat controls.

Use WebSocket for live updates.

Build the frontend as static assets and serve it through FastAPI.

Normal demonstration must not require a separate Node process.

Use a single dashboard URL:

http://localhost:8000

## 11. Root Build Interface

Implement a root Makefile.

Required commands:

make build
make load
make unload
make status
make run
make demo
make stop
make test
make stress
make clean

All commands must work inside the VM.

Document the required execution order.

## 12. Testing

Implement:

- Driver lifecycle tests.
- Service registration tests.
- Heartbeat tests.
- Timeout tests.
- Recovery tests.
- Invalid input tests.
- Event-buffer tests.
- Concurrent access tests.
- Multiple-service tests.
- Backend integration tests.
- WebSocket tests.
- Full demonstration tests.

Stress tests must support configurable service counts.

Measure:

- Heartbeat throughput.
- Timeout detection delay.
- Recovery detection delay.
- Event processing latency.
- Buffer utilization.
- CPU usage.
- Memory usage.

Record actual values.

Do not fabricate performance measurements.

## 13. Demonstration

The complete demonstration must follow this sequence:

1. Start the VM.
2. Load the kernel module.
3. Start FastAPI.
4. Register three simulated services.
5. Display healthy service states.
6. Stop Worker heartbeat.
7. Wait for kernel timeout detection.
8. Display SERVICE_FAILED.
9. Resume Worker heartbeat.
10. Display SERVICE_RECOVERED.
11. Show updated dashboard statistics.

The workflow must be repeatable.

## 14. Documentation

Produce:

- README.md
- docs/architecture.md
- docs/kernel-driver.md
- docs/api.md
- docs/vm-setup.md
- docs/testing.md
- docs/demo-guide.md

Include:

- Windows setup instructions.
- Linux setup instructions.
- Vagrant commands.
- Resource requirements.
- Architecture diagram.
- Kernel data structures.
- IOCTL specification.
- Testing results.
- Screenshots.
- Known limitations.

## 15. Development Order

Implement in strict dependency order:

1. VM provisioning.
2. Kernel module skeleton.
3. Character device.
4. IOCTL interface.
5. Service registry.
6. Heartbeat processing.
7. Timer and workqueue.
8. Event buffer.
9. C CLI.
10. Python simulator.
11. FastAPI backend.
12. React frontend.
13. Integration testing.
14. Stress testing.
15. Documentation.

Do not skip checkpoints.

Do not start dashboard implementation before the kernel driver and CLI are verified.

## 16. Acceptance Criteria

The final application must:

- Work on Windows and Linux hosts.
- Use VirtualBox and Vagrant.
- Run a headless Ubuntu guest.
- Operate on the balanced 2 GB RAM profile.
- Build against the running guest kernel.
- Load and unload the custom module.
- Detect heartbeat timeouts in kernel space.
- Generate genuine kernel events.
- Deliver events to user space.
- Display live service status in React.
- Support failure and recovery demonstrations.
- Pass the documented functional and integration tests.
- Be reproducible from a fresh checkout.

Prioritize correctness, low resource consumption, kernel safety, reproducibility and syllabus alignment.

Do not add unnecessary features until every acceptance criterion is satisfied.
