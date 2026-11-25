from datetime import datetime
from typing import Optional
import uuid as uuid_lib

from pydantic import BaseModel, Field as PydanticField
from sqlmodel import Field, SQLModel


class Person(SQLModel, table=True):
    __tablename__ = "persons"

    id: Optional[int] = Field(default=None, primary_key=True)
    uuid: str = Field(default_factory=lambda: str(uuid_lib.uuid4()), unique=True)
    name: str
    employee_code: str = ""
    department: str = ""
    role: str = "member"
    photo_path: str = ""
    is_active: int = 1
    created_at: str = Field(default_factory=lambda: datetime.now().strftime("%Y-%m-%d %H:%M:%S"))


class FaceEmbedding(SQLModel, table=True):
    __tablename__ = "face_embeddings"

    id: Optional[int] = Field(default=None, primary_key=True)
    person_id: int = Field(foreign_key="persons.id")
    vector_blob: bytes
    model_name: str = "sface_2021dec"
    created_at: str = Field(default_factory=lambda: datetime.now().strftime("%Y-%m-%d %H:%M:%S"))


class AccessLog(SQLModel, table=True):
    __tablename__ = "access_logs"

    id: Optional[int] = Field(default=None, primary_key=True)
    person_id: Optional[int] = Field(default=None, foreign_key="persons.id")
    person_name: str = "未知人员"
    liveness_status: str = "UNKNOWN"
    liveness_score: float = 0.0
    similarity_score: float = 0.0
    snapshot_path: str = ""
    created_at: str = Field(default_factory=lambda: datetime.now().strftime("%Y-%m-%d %H:%M:%S"))


class PersonCreate(BaseModel):
    name: str = PydanticField(min_length=1, max_length=64)
    employee_code: str = PydanticField(default="", max_length=32)
    department: str = PydanticField(default="", max_length=64)
    role: str = PydanticField(default="member", max_length=32)


class PersonRead(BaseModel):
    id: int
    uuid: str
    name: str
    employee_code: str
    department: str
    role: str
    is_active: int
    created_at: str
    embedding_count: int = 0


class AccessLogCreate(BaseModel):
    person_id: Optional[int] = None
    person_name: str = "未知人员"
    liveness_status: str = "REAL"
    liveness_score: float = 0.0
    similarity_score: float = 0.0


class DashboardStats(BaseModel):
    person_count: int
    today_access_count: int
    spoof_blocked_count: int
    cpu_temp_c: Optional[float]
