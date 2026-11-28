# KernelPulse

> **Linux Kernel-Based Service Health Monitoring and Incident Notification System**  
> *Subject: Linux Device Drivers (22EC756)*

KernelPulse is a software-only Linux kernel character device driver project that detects missed application heartbeats, generates failure and recovery events directly within the kernel, and surfaces real-time metrics through a high-performance web dashboard.

---

## Architecture Overview

```
+-------------------------------------------------------------+
|                      Host Machine                           |
|       (Windows 10/11 or Linux x86-64, >= 8 GB RAM)          |
|                                                             |
|   Web Browser ------------------------> Port 8000           |
+-------------------------------------------|-----------------+
                                            |
                                            v (Forwarded NAT)
+-------------------------------------------------------------+
|               Vagrant / VirtualBox Guest VM                 |
|             (Ubuntu Server 24.04 LTS Noble)                 |
|                                                             |
|  +---------------------+        +------------------------+  |
|  |   FastAPI Backend   | <----> |   Service Simulator    |  |
|  | (Serves Dashboard)  |        |    (Python AsyncIO)    |  |
|  +----------+----------+        +-----------+------------+  |
|             |                               |               |
|             +-------------+  +--------------+               |
|                           |  |                              |
|                           v  v                              |
|               User-Space C CLI Utility                      |
|                           |                                 |
|  ~~~~~~~~~~~~~~~~~~~~~~~~~|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~  |
|                   IOCTL / Character Device                  |
|  ~~~~~~~~~~~~~~~~~~~~~~~~~|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~  |
|                           v                                 |
|         /dev/kernelpulse (Kernel Device Driver)             |
|   - Service Registry & Heartbeat Engine                     |
|   - Kernel Timer & Workqueue Timeout Detection              |
|   - Bounded Ring Buffer & Incident Event Stream             |
+-------------------------------------------------------------+
```

---

## Quick Setup

KernelPulse runs in a self-contained, headless Ubuntu 24.04 virtual machine using Vagrant and VirtualBox. No compiler or kernel headers are required on the host system.

### Prerequisites
- [VirtualBox](https://www.virtualbox.org/) (>= 7.0)
- [Vagrant](https://developer.hashicorp.com/vagrant/downloads) (>= 2.3)

### Starting the Environment
```bash
# Clone the repository
git clone <repo-url>
cd kernel-pulse

# Start and provision the guest virtual machine (Balanced profile: 2 GB RAM, 1 vCPU)
vagrant up

# Connect to the guest VM
vagrant ssh
```

For detailed configuration options, resource profiles (Compact, Balanced, Expanded), and troubleshooting, refer to [docs/vm-setup.md](file:///home/om/projects/kernel-pulse/docs/vm-setup.md).

For full architectural specifications and implementation milestones, see [PLAN.md](file:///home/om/projects/kernel-pulse/PLAN.md).
