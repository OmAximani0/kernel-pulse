# KernelPulse — Master Build & Control Interface
# Linux Device Drivers (22EC756)

SHELL := /bin/bash
VENV_PYTHON := $(shell if [ -f /home/vagrant/venv/bin/python ]; then echo /home/vagrant/venv/bin/python; elif [ -f .venv/bin/python ]; then echo .venv/bin/python; else echo python3; fi)
VENV_UVICORN := $(shell if [ -f /home/vagrant/venv/bin/uvicorn ]; then echo /home/vagrant/venv/bin/uvicorn; elif [ -f .venv/bin/uvicorn ]; then echo .venv/bin/uvicorn; else echo uvicorn; fi)

.PHONY: all build load unload status run demo stop test stress clean help

all: build

help:
	@echo "KernelPulse Build Interface:"
	@echo "  make build   - Build kernel module, C CLI, and frontend assets"
	@echo "  make load    - Load kernel module into Linux kernel"
	@echo "  make unload  - Unload kernel module from Linux kernel"
	@echo "  make status  - Check module, device, and process status"
	@echo "  make run     - Start FastAPI backend and dashboard at http://localhost:8000"
	@echo "  make demo    - Execute the automated 11-step evaluation sequence"
	@echo "  make stop    - Stop running backend and simulator processes"
	@echo "  make test    - Run automated test suite"
	@echo "  make stress  - Run multi-service stress benchmark"
	@echo "  make clean   - Remove all build and intermediate artifacts"

build:
	@echo "==> Building Linux kernel module..."
	$(MAKE) -C driver
	@echo "==> Building C diagnostic CLI (kp-cli)..."
	$(MAKE) -C userspace/cli
	@echo "==> Building static React dashboard..."
	cd frontend && npm install && npm run build
	@echo "==> All components built successfully."

load:
	@echo "==> Loading KernelPulse driver..."
	@if lsmod | grep -q "^kernelpulse"; then \
		echo "Module kernelpulse is already loaded."; \
	else \
		sudo insmod driver/kernelpulse.ko; \
		sleep 0.5; \
		if [ -e /dev/kernelpulse ]; then \
			sudo chmod 666 /dev/kernelpulse; \
			echo "Loaded /dev/kernelpulse successfully (permissions set to 0666)."; \
		else \
			echo "ERROR: /dev/kernelpulse not created by udev."; exit 1; \
		fi \
	fi

unload:
	@echo "==> Unloading KernelPulse driver..."
	@if lsmod | grep -q "^kernelpulse"; then \
		sudo rmmod kernelpulse; \
		echo "Unloaded kernelpulse successfully."; \
	else \
		echo "Module kernelpulse is not loaded."; \
	fi

status:
	@echo "=== KernelPulse System Status ==="
	@echo "-- Kernel Module --"
	@if lsmod | grep -q "^kernelpulse"; then \
		lsmod | grep "^kernelpulse"; \
		echo "Device node: $$(ls -l /dev/kernelpulse 2>/dev/null || echo 'Not found')"; \
	else \
		echo "Module kernelpulse is NOT loaded."; \
	fi
	@echo "-- CLI Binary --"
	@if [ -x userspace/cli/kp-cli ]; then \
		echo "userspace/cli/kp-cli: Present"; \
	else \
		echo "userspace/cli/kp-cli: Not built (run 'make build')"; \
	fi
	@echo "-- Backend Server (Port 8000) --"
	@if pgrep -f "userspace.backend.main:app" > /dev/null; then \
		echo "FastAPI Backend: RUNNING (PID: $$(pgrep -f 'userspace.backend.main:app'))"; \
	else \
		echo "FastAPI Backend: STOPPED"; \
	fi

run:
	@echo "==> Starting KernelPulse FastAPI backend on http://0.0.0.0:8000..."
	PYTHONPATH=. $(VENV_UVICORN) userspace.backend.main:app --host 0.0.0.0 --port 8000

demo:
	@echo "==> Executing automated 11-step evaluation sequence..."
	bash scripts/demo.sh

stop:
	@echo "==> Stopping backend and simulator processes..."
	@-pkill -f "userspace.backend.main:app" 2>/dev/null || true
	@-pkill -f "userspace/simulator/simulator.py" 2>/dev/null || true
	@echo "Stopped."

test:
	@echo "==> Running automated test suite..."
	PYTHONPATH=. $(VENV_PYTHON) tests/test_integration.py

stress:
	@echo "==> Running multi-service stress benchmark..."
	PYTHONPATH=. $(VENV_PYTHON) tests/test_stress.py

clean:
	@echo "==> Cleaning driver artifacts..."
	-$(MAKE) -C driver clean 2>/dev/null || true
	@echo "==> Cleaning CLI artifacts..."
	-$(MAKE) -C userspace/cli clean 2>/dev/null || true
	@echo "==> Cleaning frontend dist..."
	-rm -rf frontend/dist 2>/dev/null || true
	@echo "==> Cleaning Python caches..."
	-find . -type d -name "__pycache__" -exec rm -rf {} + 2>/dev/null || true
	@echo "Clean completed."
