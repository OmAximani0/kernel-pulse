#!/usr/bin/env bash
# KernelPulse Guest VM Provisioning Script
# Ensures all build tools, kernel headers, Python environment, and Node runtimes are installed idempotently.

set -euo pipefail

export DEBIAN_FRONTEND=noninteractive

echo "==> [KernelPulse] Updating package lists..."
apt-get update -y

echo "==> [KernelPulse] Installing core build tools (GCC, Make, pkg-config, kmod)..."
apt-get install -y --no-install-recommends \
    build-essential \
    gcc \
    make \
    pkg-config \
    curl \
    git \
    kmod

echo "==> [KernelPulse] Installing matching Linux kernel headers for $(uname -r)..."
if ! apt-get install -y --no-install-recommends "linux-headers-$(uname -r)"; then
    echo "Direct package linux-headers-$(uname -r) not found; installing linux-headers-generic..."
    apt-get install -y --no-install-recommends linux-headers-generic linux-generic
fi

echo "==> [KernelPulse] Installing Python 3 and virtual environment packages..."
apt-get install -y --no-install-recommends \
    python3 \
    python3-pip \
    python3-venv \
    python3-dev

echo "==> [KernelPulse] Installing Node.js and npm..."
apt-get install -y --no-install-recommends \
    nodejs \
    npm

echo "==> [KernelPulse] Setting up Python virtual environment..."
VENV_DIR="/home/vagrant/venv"

if [ ! -d "${VENV_DIR}" ]; then
    echo "Creating virtual environment at ${VENV_DIR}..."
    python3 -m venv "${VENV_DIR}"
    chown -R vagrant:vagrant "${VENV_DIR}"
fi

# Ensure pip is up to date in the virtual environment
"${VENV_DIR}/bin/pip" install --upgrade pip setuptools wheel

# Auto-activate virtual environment for vagrant user on shell login
BASHRC="/home/vagrant/.bashrc"
ACTIVATE_LINE="source ${VENV_DIR}/bin/activate"
if ! grep -Fxq "${ACTIVATE_LINE}" "${BASHRC}" 2>/dev/null; then
    echo "" >> "${BASHRC}"
    echo "# KernelPulse Virtual Environment" >> "${BASHRC}"
    echo "${ACTIVATE_LINE}" >> "${BASHRC}"
fi

echo "==> [KernelPulse] Verifying installed toolchain..."
echo "  - Linux Kernel:   $(uname -r)"
echo "  - Kernel Headers: $(dpkg -l "linux-headers-$(uname -r)" | awk '/^ii/{print $2, $3}')"
echo "  - GCC:            $(gcc --version | head -n1)"
echo "  - Make:           $(make --version | head -n1)"
echo "  - Python:         $(python3 --version)"
echo "  - Venv Python:    $("${VENV_DIR}/bin/python" --version)"
echo "  - Node.js:        $(node -v)"
echo "  - npm:            $(npm -v)"

echo "==> [KernelPulse] VM Provisioning successfully finished."
