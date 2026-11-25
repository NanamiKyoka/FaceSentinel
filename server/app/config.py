import os
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent
PROJECT_ROOT = BASE_DIR.parent

DEFAULT_DB_PATH = PROJECT_ROOT / "data" / "facesentinel.db"
DB_PATH = Path(os.environ.get("FACESENTINEL_DB_PATH", str(DEFAULT_DB_PATH))).resolve()
WEB_DIR = BASE_DIR / "web"
HOST = os.environ.get("FACESENTINEL_HOST", "0.0.0.0")
PORT = int(os.environ.get("FACESENTINEL_PORT", "8000"))
