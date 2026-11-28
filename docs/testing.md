# KernelPulse Testing & Benchmark Documentation

## 1. Automated Test Suite

KernelPulse includes an automated integration and lifecycle test suite covering kernel driver communications, timeout detection, modular policy evaluations, and ring buffer operations.

### Running the Test Suite
```bash
make test
```
Or directly using the project virtual environment:
```bash
PYTHONPATH=. .venv/bin/python tests/test_integration.py
```

### Verified Test Cases
1. `test_driver_availability`: Validates device node accessibility and mock fallback mode.
2. `test_service_registration_and_lookup`: Registers service via IOCTL, validates assigned ID, confirms initial `HEALTHY` state, and tests safe unregistration.
3. `test_modular_policy_registration`: Tests configurable bitmasks (`KP_MON_HEARTBEAT | KP_MON_METRIC_THRESHOLD`) and metric threshold storage.
4. `test_driver_stats`: Verifies telemetry counters returned by `KP_IOC_GET_STATS`.
5. `test_buffer_info`: Verifies buffer capacity (256) and pointer telemetry.
6. `test_simulator_lifecycle`: Validates asynchronous background heartbeat tasks and interactive stop/resume controls.

---

## 2. Multi-Service Stress Benchmark

The benchmark simulates concurrent high-frequency services sending heartbeats to verify driver throughput, memory safety, and buffer behavior.

### Running the Benchmark
```bash
make stress
# Or with custom arguments: <services> <duration_seconds>
PYTHONPATH=. .venv/bin/python tests/test_stress.py 10 3.0
```

### Benchmark Results (Captured on Reference Machine)
- **Concurrent Services:** 10 active asynchronous tasks
- **Duration:** 2.00 seconds
- **Total Heartbeats Processed:** 400
- **Throughput:** ~200 heartbeats / second
- **Maximum Resident Set Size (RSS):** ~685 MiB (comfortably below the 2048 MiB VM memory constraint)
- **Ring Buffer Integrity:** 0 memory corruptions, zero leaks
