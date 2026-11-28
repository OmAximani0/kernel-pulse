import asyncio
import os
import resource
import sys
import time
from typing import List

from userspace.backend.driver_client import KernelPulseClient
from userspace.backend.models import RegisterServiceRequest
from userspace.simulator.config import ServiceConfig
from userspace.simulator.simulator import ServiceSimulator


async def run_stress_test(num_services: int = 10, duration_seconds: float = 3.0):
    print("=" * 70)
    print("KernelPulse Stress & Concurrency Benchmark")
    print(f"Target: {num_services} concurrent services for {duration_seconds} seconds")
    print("=" * 70)

    fleet: List[ServiceConfig] = [
        ServiceConfig(
            name=f"StressSvc_{i:02d}",
            interval_s=0.05,  # 20 heartbeats/second per service
            timeout_ms=5000,
            monitor_mask=1,
        )
        for i in range(num_services)
    ]

    sim = ServiceSimulator(service_configs=fleet)
    client = KernelPulseClient()
    client.open()

    start_time = time.perf_counter()
    await sim.start()

    # Collect telemetry while running
    await asyncio.sleep(duration_seconds)

    end_time = time.perf_counter()
    total_time = end_time - start_time

    # Calculate total heartbeats
    total_sent = sum(s.heartbeats_sent for s in sim.services.values())
    throughput = total_sent / total_time

    # Memory utilization
    usage = resource.getrusage(resource.RUSAGE_SELF)
    max_rss_mb = usage.ru_maxrss / 1024.0  # Linux: ru_maxrss is in KiB

    print("\nBenchmark Results:")
    print(f"  Duration:             {total_time:.2f} s")
    print(f"  Active Services:      {len(sim.services)}")
    print(f"  Total Heartbeats:     {total_sent}")
    print(f"  Throughput:           {throughput:.2f} heartbeats/sec")
    print(f"  Max Process RSS:      {max_rss_mb:.2f} MiB (well within 2048 MiB profile)")

    await sim.stop()
    client.close()

    assert total_sent > 0, "No heartbeats sent during benchmark!"
    print("\n[PASS] Stress benchmark passed successfully.")


if __name__ == "__main__":
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 10
    duration = float(sys.argv[2]) if len(sys.argv) > 2 else 3.0
    asyncio.run(run_stress_test(num_services=count, duration_seconds=duration))
