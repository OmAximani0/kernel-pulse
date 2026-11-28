# KernelPulse Virtual Machine Setup Guide

This guide documents the prerequisites, configuration options, and instructions to bring up the isolated headless guest environment for **KernelPulse** on Windows and Linux hosts.

---

## 1. Prerequisites

### Host System Requirements
- **Architecture:** x86-64
- **RAM:** Minimum 8 GB host RAM recommended.
- **Virtualization:** Hardware virtualization (VT-x / AMD-V) must be enabled in your BIOS/UEFI.

### Required Host Software
You only need two tools on your host:
1. **Oracle VirtualBox** (>= 7.0): [Download VirtualBox](https://www.virtualbox.org/)
2. **HashiCorp Vagrant** (>= 2.3): [Download Vagrant](https://developer.hashicorp.com/vagrant/downloads)

> [!NOTE]
> No host-side GCC, Python, Node.js, or Linux kernel headers are required. All compilation and execution occur inside the headless Ubuntu guest.

---

## 2. Resource Profiles

KernelPulse supports three hardware resource profiles via the `KP_PROFILE` environment variable:

| Profile | Memory | vCPUs | Target System |
| :--- | :--- | :--- | :--- |
| **Compact** | 1536 MiB | 1 | Low-spec laptops (dual-core, 8 GB RAM) |
| **Balanced** *(Default)* | 2048 MiB | 1 | Standard development environment |
| **Expanded** | 3072 MiB | 2 | Higher performance for builds & stress tests |

---

## 3. Quick Start

### Starting the VM

#### Linux Host:
```bash
# Default (Balanced profile: 2048 MB, 1 vCPU)
vagrant up

# Or with a specific profile
KP_PROFILE=compact vagrant up
KP_PROFILE=expanded vagrant up
```

#### Windows Host (PowerShell):
```powershell
# Default (Balanced profile)
vagrant up

# Or with a specific profile
$env:KP_PROFILE="compact"; vagrant up
```

### Accessing the VM
```bash
vagrant ssh
```
Once connected, the project directory is shared at:
```bash
cd /workspace
```
The pre-configured Python virtual environment (`/home/vagrant/venv`) is automatically activated upon login.

### Accessing the Web Dashboard
Guest port `8000` is forwarded to `127.0.0.1:8080` on the host:
- Open in your browser: `http://localhost:8080` (or `http://localhost:8000` when running directly on a Linux host)

---

## 4. Common Vagrant Commands

- **Check VM status:** `vagrant status`
- **SSH into VM:** `vagrant ssh`
- **Re-run provisioning (idempotent):** `vagrant provision`
- **Suspend VM (pause):** `vagrant suspend`
- **Resume VM:** `vagrant resume`
- **Shut down VM gracefully:** `vagrant halt`
- **Destroy VM:** `vagrant destroy -f`
- **Rebuild from scratch:** `vagrant reload --provision`

---

## 5. Directory Mapping & Persistence
- Host `./` $\rightarrow$ Guest `/workspace`
- Edits made on the host (in your favorite IDE) immediately reflect inside `/workspace` in the guest.
- VM builds and kernel modules compile inside the guest without polluting host files.
