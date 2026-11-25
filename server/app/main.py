from contextlib import asynccontextmanager
from pathlib import Path
import platform
from typing import List, Optional

from fastapi import Depends, FastAPI, HTTPException, WebSocket, WebSocketDisconnect
from fastapi.responses import FileResponse
from fastapi.staticfiles import StaticFiles
from sqlalchemy import func, text
from sqlmodel import Session, select

from .config import DB_PATH, WEB_DIR
from .database import get_session, init_db
from .models import AccessLog, AccessLogCreate, DashboardStats, FaceEmbedding, Person, PersonCreate, PersonRead


class ConnectionManager:
    def __init__(self) -> None:
        self.active_connections: List[WebSocket] = []

    async def connect(self, websocket: WebSocket) -> None:
        await websocket.accept()
        self.active_connections.append(websocket)

    def disconnect(self, websocket: WebSocket) -> None:
        if websocket in self.active_connections:
            self.active_connections.remove(websocket)

    async def broadcast_json(self, payload: dict) -> None:
        disconnected: List[WebSocket] = []
        for connection in self.active_connections:
            try:
                await connection.send_json(payload)
            except Exception:
                disconnected.append(connection)
        for conn in disconnected:
            self.disconnect(conn)


ws_manager = ConnectionManager()


def read_cpu_temp() -> Optional[float]:
    thermal_file = Path("/sys/class/thermal/thermal_zone0/temp")
    if not thermal_file.exists():
        return None
    try:
        milli_c = float(thermal_file.read_text(encoding="utf-8").strip())
        return round(milli_c / 1000.0, 1)
    except Exception:
        return None


@asynccontextmanager
async def lifespan(_app: FastAPI):
    init_db()
    yield


app = FastAPI(title="FaceSentinel Web 管理与监控后端", version="0.1.0", lifespan=lifespan)

assets_dir = WEB_DIR / "assets"
assets_dir.mkdir(parents=True, exist_ok=True)
app.mount("/assets", StaticFiles(directory=assets_dir), name="assets")


@app.get("/", include_in_schema=False)
def serve_dashboard():
    return FileResponse(WEB_DIR / "index.html")


@app.get("/api/health")
def health_check():
    return {
        "status": "ok",
        "platform": f"{platform.system()} {platform.machine()}",
        "db_path": str(DB_PATH),
        "cpu_temp_c": read_cpu_temp(),
    }


@app.get("/api/stats", response_model=DashboardStats)
def get_stats(session: Session = Depends(get_session)):
    person_count = session.exec(
        select(func.count(Person.id)).where(Person.is_active == 1)
    ).one()
    today_access = session.exec(
        text("SELECT COUNT(*) FROM access_logs WHERE date(created_at) = date('now', 'localtime')")
    ).scalar_one()
    spoof_blocked = session.exec(
        select(func.count(AccessLog.id)).where(
            AccessLog.liveness_status.in_(["PAPER_SPOOF", "SCREEN_SPOOF"])
        )
    ).one()
    return DashboardStats(
        person_count=int(person_count or 0),
        today_access_count=int(today_access or 0),
        spoof_blocked_count=int(spoof_blocked or 0),
        cpu_temp_c=read_cpu_temp(),
    )


@app.get("/api/persons", response_model=List[PersonRead])
def list_persons(limit: int = 100, session: Session = Depends(get_session)):
    persons = session.exec(
        select(Person).where(Person.is_active == 1).order_by(Person.id.desc()).limit(limit)
    ).all()
    results: List[PersonRead] = []
    for p in persons:
        emb_count = session.exec(
            select(func.count(FaceEmbedding.id)).where(FaceEmbedding.person_id == p.id)
        ).one()
        results.append(
            PersonRead(
                id=p.id,
                uuid=p.uuid,
                name=p.name,
                employee_code=p.employee_code,
                department=p.department,
                role=p.role,
                is_active=p.is_active,
                created_at=p.created_at,
                embedding_count=int(emb_count or 0),
            )
        )
    return results


@app.post("/api/persons", response_model=PersonRead, status_code=201)
async def create_person(payload: PersonCreate, session: Session = Depends(get_session)):
    person = Person(
        name=payload.name.strip(),
        employee_code=payload.employee_code.strip(),
        department=payload.department.strip(),
        role=payload.role.strip(),
    )
    session.add(person)
    session.commit()
    session.refresh(person)
    await ws_manager.broadcast_json({"type": "persons_changed"})
    return PersonRead(
        id=person.id,
        uuid=person.uuid,
        name=person.name,
        employee_code=person.employee_code,
        department=person.department,
        role=person.role,
        is_active=person.is_active,
        created_at=person.created_at,
        embedding_count=0,
    )


@app.delete("/api/persons/{person_id}")
async def delete_person(person_id: int, session: Session = Depends(get_session)):
    person = session.get(Person, person_id)
    if not person:
        raise HTTPException(status_code=404, detail="未找到对应人员")
    session.delete(person)
    session.commit()
    await ws_manager.broadcast_json({"type": "persons_changed"})
    return {"deleted": person_id}


@app.get("/api/logs", response_model=List[AccessLog])
def list_logs(limit: int = 50, session: Session = Depends(get_session)):
    return session.exec(
        select(AccessLog).order_by(AccessLog.id.desc()).limit(limit)
    ).all()


@app.post("/api/logs", response_model=AccessLog, status_code=201)
async def create_log(payload: AccessLogCreate, session: Session = Depends(get_session)):
    log = AccessLog(
        person_id=payload.person_id,
        person_name=payload.person_name,
        liveness_status=payload.liveness_status,
        liveness_score=payload.liveness_score,
        similarity_score=payload.similarity_score,
    )
    session.add(log)
    session.commit()
    session.refresh(log)
    await ws_manager.broadcast_json({"type": "new_log", "data": log.model_dump()})
    return log


@app.websocket("/ws/events")
async def events_websocket(websocket: WebSocket):
    await ws_manager.connect(websocket)
    try:
        while True:
            await websocket.receive_text()
    except WebSocketDisconnect:
        ws_manager.disconnect(websocket)
