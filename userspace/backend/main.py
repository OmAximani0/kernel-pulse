import asyncio
from contextlib import asynccontextmanager
import logging
import os
from pathlib import Path
from typing import List, Optional

from fastapi import FastAPI, HTTPException, WebSocket, WebSocketDisconnect, status
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse
from fastapi.staticfiles import StaticFiles

from userspace.backend.driver_client import KernelPulseClient
from userspace.backend.event_consumer import EventConsumer
from userspace.backend.models import (
    BufferInfoResponse,
    DriverStatsResponse,
    EventResponse,
    HealthResponse,
    RegisterServiceRequest,
    ServiceResponse,
)
from userspace.simulator.simulator import ServiceSimulator

logging.basicConfig(
    level=logging.INFO,
    format="[%(asctime)s] [%(levelname)s] [backend] %(message)s",
    datefmt="%H:%M:%S",
)
logger = logging.getLogger("kernelpulse.backend")

# Frontend static distribution path
FRONTEND_DIST_DIR = Path(__file__).resolve().parent.parent.parent / "frontend" / "dist"

driver_client = KernelPulseClient()
event_consumer = EventConsumer()
simulator = ServiceSimulator()


@asynccontextmanager
async def lifespan(app: FastAPI):
    # Startup sequence
    loop = asyncio.get_running_loop()
    event_consumer.set_event_loop(loop)
    event_consumer.start()

    # Start the simulator tasks in background
    await simulator.start()
    logger.info("KernelPulse FastAPI backend running on port 8000.")

    yield

    # Shutdown sequence
    logger.info("KernelPulse backend shutting down...")
    await simulator.stop()
    event_consumer.stop()
    driver_client.close()
    logger.info("Backend teardown completed.")


app = FastAPI(
    title="KernelPulse Backend API",
    description="Linux Kernel-Based Service Health Monitoring REST & WebSocket Service",
    version="0.1.0",
    lifespan=lifespan,
)

# Enable CORS for development frontend
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)


# REST Endpoints per PLAN.md Section 9

@app.get("/api/health", response_model=HealthResponse)
async def get_health():
    driver_up = driver_client.is_driver_available()
    services = driver_client.list_services()
    return HealthResponse(
        status="HEALTHY" if driver_up else "MOCK_MODE",
        driver_available=driver_up,
        active_services=len(services),
        simulator_active=simulator.running,
    )


@app.get("/api/services", response_model=List[ServiceResponse])
async def list_services():
    return driver_client.list_services()


@app.get("/api/services/{service_id}", response_model=ServiceResponse)
async def get_service(service_id: int):
    svc = driver_client.get_service(service_id)
    if not svc:
        raise HTTPException(
            status_code=status.HTTP_404_NOT_FOUND,
            detail=f"Service ID {service_id} not found",
        )
    return svc


@app.post("/api/services", response_model=ServiceResponse, status_code=status.HTTP_201_CREATED)
async def register_service(req: RegisterServiceRequest):
    sid = driver_client.register_service(req)
    if not sid:
        raise HTTPException(
            status_code=status.HTTP_400_BAD_REQUEST,
            detail="Failed to register service with driver",
        )
    svc = driver_client.get_service(sid)
    if not svc:
        raise HTTPException(status_code=status.HTTP_500_INTERNAL_SERVER_ERROR, detail="Service registered but fetch failed")
    return svc


@app.post("/api/services/{service_id}/stop")
async def stop_service_heartbeat(service_id: int):
    success = simulator.stop_heartbeat(service_id)
    if not success:
        # Fallback if service registered externally
        logger.warning("Service ID %d not in simulator fleet, could not stop heartbeat", service_id)
        raise HTTPException(status_code=status.HTTP_404_NOT_FOUND, detail=f"Service ID {service_id} not controlled by simulator")
    return {"status": "success", "message": f"Stopped heartbeat for service ID {service_id}. Kernel timeout expected."}


@app.post("/api/services/{service_id}/resume")
async def resume_service_heartbeat(service_id: int):
    success = simulator.resume_heartbeat(service_id)
    if not success:
        raise HTTPException(status_code=status.HTTP_404_NOT_FOUND, detail=f"Service ID {service_id} not controlled by simulator")
    return {"status": "success", "message": f"Resumed heartbeat for service ID {service_id}. Kernel recovery expected."}


@app.post("/api/services/{service_id}/unregister")
async def unregister_service(service_id: int):
    simulator.stop_heartbeat(service_id)
    success = driver_client.unregister_service(service_id)
    if not success:
        raise HTTPException(status_code=status.HTTP_404_NOT_FOUND, detail=f"Failed to unregister service ID {service_id}")
    return {"status": "success", "message": f"Unregistered service ID {service_id}"}


@app.get("/api/events", response_model=List[EventResponse])
async def get_events(limit: int = 50):
    return event_consumer.get_recent_events(limit=limit)


@app.get("/api/stats", response_model=DriverStatsResponse)
async def get_driver_stats():
    return driver_client.get_stats()


@app.get("/api/buffer", response_model=BufferInfoResponse)
async def get_buffer_info():
    return driver_client.get_buffer_info()


# WebSocket Real-Time Event Stream

@app.websocket("/ws/events")
async def websocket_events(websocket: WebSocket):
    await event_consumer.connect_websocket(websocket)
    try:
        while True:
            # Keepalive receiver
            _ = await websocket.receive_text()
    except WebSocketDisconnect:
        event_consumer.disconnect_websocket(websocket)
    except Exception:
        event_consumer.disconnect_websocket(websocket)


# Static frontend mounting and SPA fallback

if FRONTEND_DIST_DIR.exists() and (FRONTEND_DIST_DIR / "index.html").exists():
    app.mount("/assets", StaticFiles(directory=FRONTEND_DIST_DIR / "assets"), name="assets")

    @app.get("/{full_path:path}")
    async def serve_spa(full_path: str):
        file_path = FRONTEND_DIST_DIR / full_path
        if file_path.exists() and file_path.is_file():
            return FileResponse(file_path)
        return FileResponse(FRONTEND_DIST_DIR / "index.html")
else:
    @app.get("/")
    async def index_placeholder():
        return {
            "message": "KernelPulse Backend API Running",
            "dashboard": "Frontend build assets not yet present in frontend/dist (Stage 8)",
            "api_docs": "/docs",
        }
