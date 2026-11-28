# KernelPulse Demonstration & Evaluation Guide

> **Target:** 20-Mark Course Evaluation (Linux Device Drivers 22EC756)

This guide walks an evaluator step-by-step through demonstrating the KernelPulse system.

---

## 1. Environment Startup

1. Open a terminal in the project directory:
   ```bash
   cd kernel-pulse
   ```
2. Start the headless virtual machine (or run locally if on a Linux kernel build host):
   ```bash
   vagrant up
   vagrant ssh
   cd /workspace
   ```
3. Build the complete system:
   ```bash
   make build
   ```
4. Load the kernel module:
   ```bash
   make load
   ```
5. Check status:
   ```bash
   make status
   ```

---

## 2. Running the Live System

1. Start the backend:
   ```bash
   make run
   ```
2. Open your web browser on the host machine at:
   ```
   http://localhost:8000
   ```
   You will see the **KernelPulse Dashboard** displaying:
   - Kernel Driver Status: **ACTIVE**
   - Live WebSocket: **CONNECTED**
   - 3 Monitored Services:
     - `API Service` (2s interval, 7s timeout)
     - `Background Worker` (3s interval, 7s timeout)
     - `Database Service` (4s interval, 7s timeout, Queue Limit: 50)

---

## 3. The 11-Step Evaluation Sequence

Run the automated evaluation sequence in a separate terminal or execute manually:
```bash
make demo
```

### Evaluator Verification Steps:
1. **Initial Liveness:** Observe that all 3 services display green `HEALTHY` badges with rising heartbeat counters.
2. **Induce Failure:** Click the red **Stop Heartbeat** button on the `Background Worker` card (or via `scripts/demo.sh`).
3. **Kernel Timeout Detection:** After 7 seconds, the Linux kernel timer expires. The deferred workqueue marks the service `FAILED` and generates a `SERVICE_FAILED` event.
4. **Dashboard Reaction:** Without refreshing the page, the card immediately flashes red `FAILED` and an entry appears in the **Incident Timeline** via WebSocket.
5. **Induce Recovery:** Click the green **Resume Heartbeat** button.
6. **Kernel Recovery Detection:** The driver receives the valid heartbeat via `write()`, transitions the service back to `HEALTHY`, and generates `SERVICE_RECOVERED`.
7. **Buffer & Analytics:** Navigate to the **Analytics & Ring Buffer** tab to observe head/tail pointer telemetry and overflow metrics.

---

## 4. Teardown
```bash
# Stop backend
make stop

# Unload driver cleanly
make unload
```
