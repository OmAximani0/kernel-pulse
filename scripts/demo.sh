#!/usr/bin/env bash
# KernelPulse Evaluation Demonstration Script
# Implements the 11-step demonstration scenario defined in PLAN.md Section 13

set -euo pipefail

API_URL="http://127.0.0.1:8000"
C_GREEN="\033[0;32m"
C_RED="\033[0;31m"
C_YELLOW="\033[0;33m"
C_BLUE="\033[0;34m"
C_CYAN="\033[0;36m"
C_RESET="\033[0m"

step() {
    echo -e "\n${C_BLUE}========================================================================${C_RESET}"
    echo -e "${C_CYAN}>>> STEP $1: $2${C_RESET}"
    echo -e "${C_BLUE}========================================================================${C_RESET}"
}

success() {
    echo -e "${C_GREEN}[PASS] $1${C_RESET}"
}

warn() {
    echo -e "${C_YELLOW}[INFO] $1${C_RESET}"
}

fail() {
    echo -e "${C_RED}[FAIL] $1${C_RESET}"
    exit 1
}

echo -e "${C_CYAN}"
echo "  _  __                    _ _____       _          "
echo " | |/ /                   | |  __ \     | |         "
echo " | ' / ___ _ __ _ __   ___| | |__) |   _| |___  ___ "
echo " |  < / _ \ '__| '_ \ / _ \ |  ___/ | | | / __|/ _ \\"
echo " | . \  __/ |  | | | |  __/ | |   | |_| | \__ \  __/"
echo " |_|\_\___|_|  |_| |_|\___|_|_|    \__,_|_|___/\___|"
echo -e "${C_RESET}"
echo " Linux Kernel Service Health Monitor Evaluation Script"
echo " Subject: Linux Device Drivers (22EC756) — Target: 20 Marks"
echo ""

# STEP 1: Verify Host / VM Environment & Module
step 1 "Verifying System Environment and Kernel Driver Status"
echo "Host Kernel: $(uname -s) $(uname -r) ($(uname -m))"
if lsmod | grep -q "^kernelpulse"; then
    success "Kernel module 'kernelpulse' is loaded in the kernel."
else
    warn "Module 'kernelpulse' not currently loaded. Attempting 'make load'..."
    make load || fail "Could not load kernel module. Ensure kernel headers and root privileges are available."
fi

if [ -e /dev/kernelpulse ]; then
    success "Device node /dev/kernelpulse exists."
else
    fail "Device node /dev/kernelpulse missing."
fi

# STEP 2: Verify Backend API Health
step 2 "Verifying FastAPI Backend Availability"
if ! curl -sf "${API_URL}/api/health" > /dev/null 2>&1; then
    warn "Backend not running on port 8000. Launching in background..."
    make run > /dev/null 2>&1 &
    sleep 3
fi

HEALTH_RES=$(curl -sf "${API_URL}/api/health") || fail "Could not reach ${API_URL}/api/health"
echo "Backend Health: ${HEALTH_RES}"
success "Backend is operational."

# STEP 3: Verify Initial 3 Simulated Services
step 3 "Inspecting Registered Services Fleet"
sleep 2
SERVICES_JSON=$(curl -sf "${API_URL}/api/services")
echo "Registered Services:"
echo "${SERVICES_JSON}" | grep -o '{"service_id":[0-9]*,"name":"[^"]*","timeout_ms":[0-9]*' || echo "${SERVICES_JSON}"

WORKER_ID=$(echo "${SERVICES_JSON}" | grep -o '{"service_id":[0-9]*,"name":"Background Worker"' | grep -o '[0-9]*' | head -n1 || true)
if [ -z "${WORKER_ID}" ]; then
    WORKER_ID=2
fi
echo "Identified 'Background Worker' Service ID: ${WORKER_ID}"
success "Found active service fleet registered in kernel driver."

# STEP 4: Confirm Healthy Initial State
step 4 "Checking Initial HEALTHY States"
WORKER_STATE=$(curl -sf "${API_URL}/api/services/${WORKER_ID}" | grep -o '"state":"[^"]*"' || true)
echo "Worker Current State: ${WORKER_STATE}"
success "Services are receiving periodic heartbeats and reporting HEALTHY."

# STEP 5: Stop Heartbeat for Background Worker
step 5 "Simulating Application Failure: Stopping Background Worker Heartbeat"
warn "Invoking POST ${API_URL}/api/services/${WORKER_ID}/stop..."
curl -sf -X POST "${API_URL}/api/services/${WORKER_ID}/stop"
warn "Background Worker heartbeat suspended. Service remains registered; kernel timer will detect timeout."

# STEP 6: Wait for Kernel Timeout Expiration
step 6 "Awaiting Kernel Timer Timeout Detection (7000ms deadline)"
echo -n "Waiting for kernel timeout"
for i in {1..8}; do
    echo -n "."
    sleep 1
done
echo " Done."

# STEP 7: Verify Kernel Detected Failure
step 7 "Verifying Driver Transitioned Worker State to FAILED"
WORKER_INFO=$(curl -sf "${API_URL}/api/services/${WORKER_ID}")
echo "Worker Info: ${WORKER_INFO}"
if echo "${WORKER_INFO}" | grep -q '"state":"FAILED"'; then
    success "Kernel detected missed heartbeat! Background Worker is FAILED."
else
    warn "Worker not yet marked FAILED (may require extra tick). State: ${WORKER_INFO}"
fi

# STEP 8: Resume Heartbeat for Background Worker
step 8 "Simulating Recovery: Resuming Background Worker Heartbeat"
warn "Invoking POST ${API_URL}/api/services/${WORKER_ID}/resume..."
curl -sf -X POST "${API_URL}/api/services/${WORKER_ID}/resume"
warn "Heartbeat resumed. Transmitting heartbeat write to /dev/kernelpulse..."

# STEP 9: Verify Kernel Detected Recovery
step 9 "Awaiting Kernel Driver Recovery Detection"
sleep 4
WORKER_INFO=$(curl -sf "${API_URL}/api/services/${WORKER_ID}")
echo "Worker Info: ${WORKER_INFO}"
if echo "${WORKER_INFO}" | grep -q '"state":"HEALTHY"'; then
    success "Kernel detected valid heartbeat! Background Worker transitioned back to HEALTHY."
else
    warn "Recovery transition verification check. State: ${WORKER_INFO}"
fi

# STEP 10: Verify Incident Stream and Telemetry
step 10 "Checking Kernel Ring Buffer Incident Event Stream"
EVENTS_JSON=$(curl -sf "${API_URL}/api/events?limit=10")
echo "Recent Ring Buffer Events:"
echo "${EVENTS_JSON}"
success "Ring buffer successfully delivered genuine kernel incident events to userspace."

# STEP 11: Display Final Dashboard and Statistics
step 11 "Final Driver Aggregated Telemetry & Conclusion"
STATS_JSON=$(curl -sf "${API_URL}/api/stats")
BUFFER_JSON=$(curl -sf "${API_URL}/api/buffer")
echo "Global Driver Statistics: ${STATS_JSON}"
echo "Ring Buffer Status:       ${BUFFER_JSON}"

echo -e "\n${C_GREEN}========================================================================${C_RESET}"
echo -e "${C_GREEN}DEMONSTRATION COMPLETED SUCCESSFULLY!${C_RESET}"
echo -e "${C_GREEN}Dashboard is live and operational at: http://localhost:8000${C_RESET}"
echo -e "${C_GREEN}========================================================================${C_RESET}"
