import asyncio
import os
import sys
import time
import unittest

from userspace.backend.driver_client import KernelPulseClient
from userspace.backend.models import RegisterServiceRequest
from userspace.simulator.config import ServiceConfig
from userspace.simulator.simulator import ServiceSimulator


class TestKernelPulseIntegration(unittest.TestCase):
    def setUp(self):
        self.client = KernelPulseClient()
        self.client.open()

    def tearDown(self):
        self.client.close()

    def test_driver_availability(self):
        is_avail = self.client.is_driver_available()
        # In mock mode or real driver mode, open() should succeed
        self.assertTrue(self.client.open() or not is_avail)

    def test_service_registration_and_lookup(self):
        req = RegisterServiceRequest(
            name="Test Service Alpha",
            timeout_ms=5000,
            monitor_mask=1,
            metric_threshold=0,
        )
        sid = self.client.register_service(req)
        self.assertIsNotNone(sid)
        self.assertGreater(sid, 0)

        svc = self.client.get_service(sid)
        self.assertIsNotNone(svc)
        self.assertEqual(svc.name, "Test Service Alpha")
        self.assertEqual(svc.timeout_ms, 5000)
        self.assertEqual(svc.state, "HEALTHY")

        # Cleanup
        unreg = self.client.unregister_service(sid)
        self.assertTrue(unreg)

    def test_modular_policy_registration(self):
        req = RegisterServiceRequest(
            name="Modular DB Service",
            timeout_ms=4000,
            monitor_mask=3,  # KP_MON_HEARTBEAT | KP_MON_METRIC_THRESHOLD
            metric_threshold=100,
        )
        sid = self.client.register_service(req)
        self.assertIsNotNone(sid)

        svc = self.client.get_service(sid)
        self.assertIsNotNone(svc)
        self.assertEqual(svc.monitor_mask, 3)
        self.assertEqual(svc.metric_threshold, 100)

        # Cleanup
        self.client.unregister_service(sid)

    def test_driver_stats(self):
        stats = self.client.get_stats()
        self.assertIsNotNone(stats)
        self.assertGreaterEqual(stats.registered_services, 0)
        self.assertGreaterEqual(stats.total_heartbeats, 0)

    def test_buffer_info(self):
        binfo = self.client.get_buffer_info()
        self.assertIsNotNone(binfo)
        self.assertEqual(binfo.capacity, 256)
        self.assertGreaterEqual(binfo.count, 0)


class TestSimulatorIntegration(unittest.IsolatedAsyncioTestCase):
    async def test_simulator_lifecycle(self):
        custom_fleet = [
            ServiceConfig(name="Sim-1", interval_s=0.5, timeout_ms=3000),
            ServiceConfig(name="Sim-2", interval_s=0.5, timeout_ms=3000),
        ]
        sim = ServiceSimulator(service_configs=custom_fleet)
        await sim.start()

        self.assertEqual(len(sim.services), 2)
        sid1 = list(sim.services.keys())[0]

        # Test stop and resume controls
        self.assertTrue(sim.stop_heartbeat(sid1))
        self.assertFalse(sim.services[sid1].is_heartbeat_running)

        self.assertTrue(sim.resume_heartbeat(sid1))
        self.assertTrue(sim.services[sid1].is_heartbeat_running)

        # Allow heartbeat task to execute briefly
        await asyncio.sleep(0.6)
        self.assertGreater(sim.services[sid1].heartbeats_sent, 0)

        await sim.stop()
        self.assertEqual(len(sim.services), 0)


if __name__ == "__main__":
    unittest.main()
