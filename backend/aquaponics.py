"""Wi-Fi transport for the P4/C6 rack inside the existing FastAPI service."""

import os
import secrets
import time
from threading import Lock
from typing import Annotated, Literal

from fastapi import APIRouter, BackgroundTasks, Depends, Header, HTTPException, Request, Response
from fastapi.responses import PlainTextResponse
from pydantic import BaseModel, ConfigDict, Field, model_validator

from . import camera_receiver, store

Action = Literal["A", "S", "L", "R", "X", "O", "B", "N", "F"]
ACTIONS = {
    "A": "双泵自动循环", "S": "全部停泵", "L": "提升一次", "R": "回流一次", "X": "复位故障",
    "O": "开启增氧", "B": "关闭增氧", "N": "开启四色补光", "F": "关闭补光",
}
ONLINE_SECONDS = 5
COMMAND_SECONDS = 3
DEVICE_ID = "AQUA-P4C6"
TIMED_CIRCULATION_MODE = 5


class Sample(BaseModel):
    model_config = ConfigDict(strict=True, extra="forbid", allow_inf_nan=False)

    boot: int = Field(ge=0, le=0xFFFFFFFF)
    upper: float = Field(ge=-50, le=150)
    lower: float = Field(ge=-50, le=150)
    temp0: float | None = Field(ge=-55, le=125)
    temp1: float | None = Field(ge=-55, le=125)
    tdsMv: float | None = Field(ge=0, le=5000)
    valid: bool
    ready: bool
    mode: int = Field(ge=0, le=5)
    pump: int = Field(ge=0, le=2)
    air: bool
    fault: int = Field(ge=0, le=9)
    tempMapped: bool = False
    ph: float | None = Field(default=None, ge=0, le=14)
    phSource: Literal["unavailable", "simulated", "measured"] = "unavailable"
    protocol: Literal[1, 2] = 1
    upperWet: bool | None = None
    lowerWet: bool | None = None
    led: Literal["disabled", "off", "segmented", "error"] | None = None
    cameraState: Literal[
        "disabled", "config_error", "psram_error", "usb_error", "waiting_camera",
        "waiting_wifi", "waiting_frame", "upload_error", "uploaded",
    ] | None = None

    @model_validator(mode="after")
    def check_ph_source(self):
        if (self.ph is None) != (self.phSource == "unavailable"):
            raise ValueError("pH value and source must agree")
        return self


class Command(BaseModel):
    action: Action
    confirmed: Literal[True]


class KeepPhoto(BaseModel):
    sha: str = Field(pattern=r"^[a-f0-9]{64}$")


def blocked_action(sample: Sample, action: Action) -> str | None:
    if action == "S":
        return None
    if action in ("O", "B", "N", "F") and sample.protocol < 2:
        return "当前主板固件未支持此指令，请更新固件"
    if action in ("N", "F"):
        return None if sample.led in ("off", "segmented", "error") else "主板未启用 WS2812 灯带"
    if action == "B":
        return None
    if sample.mode == TIMED_CIRCULATION_MODE:
        if action in ("L", "R", "X"):
            return "定时循环使用双泵交替和增氧循环"
        if not sample.ready or sample.fault:
            return "主板尚未就绪或报告故障"
        return None
    if not sample.ready or not sample.valid:
        return "泵负载未解锁或液位无效"
    if action == "X":
        if sample.fault in (0, 9):
            return "当前没有可复位的故障"
    elif sample.fault:
        return "请先排除主板故障"
    if action == "R" and sample.upperWet is False:
        return "上层液位过低"
    if action in ("A", "L", "O", "X") and sample.lowerWet is False:
        return "下层液位过低"
    return None


def device_key():
    key = os.getenv("HYDRO_AQUA_DEVICE_KEY", "")
    return key if 24 <= len(key) <= 128 and key.isascii() and key.isalnum() else ""


def authenticate_device(x_device_key: Annotated[str, Header()] = ""):
    key = device_key()
    if not key or not secrets.compare_digest(x_device_key.encode(), key.encode()):
        raise HTTPException(403, "主板密钥无效或尚未配置")


def router(actor, teacher, editor, demo, save_photo):
    routes = APIRouter(prefix="/api/aquaponics", tags=["aquaponics"])
    lock = Lock()
    latest: Sample | None = None
    seen = 0.0
    received_at = None
    pending: tuple[Action, float] | None = None

    def environment():
        with lock:
            age = time.monotonic() - seen
            if not device_key() or latest is None or age >= ONLINE_SECONDS:
                return None
            sample, stamp = latest, received_at
        measured_levels = sample.valid and sample.ready and sample.mode != TIMED_CIRCULATION_MODE
        candidates = [
            ("upper_level", sample.upper if measured_levels else None, "%"),
            ("lower_level", sample.lower if measured_levels else None, "%"),
            ("upper_water_temp", sample.temp0 if sample.tempMapped else None, "°C"),
            ("lower_water_temp", sample.temp1 if sample.tempMapped else None, "°C"),
            ("tds_signal", sample.tdsMv, "mV"),
            ("ph", sample.ph if sample.phSource == "measured" else None, "pH"),
        ]
        readings = [(name, value, unit) for name, value, unit in candidates if value is not None]
        if not readings:
            return None
        return {
            "device": DEVICE_ID, "source": "p4_http", "ts": stamp, "age_seconds": round(age, 1),
            "is_stale": False, "values": {name: value for name, value, _ in readings},
            "units": {name: unit for name, _, unit in readings},
        }

    @routes.post("/camera", dependencies=[Depends(authenticate_device)])
    async def upload_photo(request: Request):
        return await camera_receiver.receive(request, "aquaponics")

    @routes.get("/camera")
    def camera_status(response: Response, user=Depends(actor)):
        response.headers["Cache-Control"] = "no-store"
        return camera_receiver.metadata(camera_receiver.latest("aquaponics", include_image=False), "aquaponics")

    @routes.get("/camera/image")
    def camera_image(sha: str | None = None, user=Depends(actor)):
        return camera_receiver.snapshot(channel="aquaponics", expected_sha=sha)

    @routes.post("/camera/retain")
    def retain_photo(photo: KeepPhoto, user=Depends(editor)):
        row = camera_receiver.latest("aquaponics")
        if not row or camera_receiver.metadata(row, "aquaponics")["stale"]:
            raise HTTPException(404, "尚无新的 P4 抓拍，请等待主板上传")
        if row["sha256"] != photo.sha:
            raise HTTPException(409, "照片已更新，请重新选取最新画面")
        return save_photo(row["image"], DEVICE_ID, "", user["role"], "p4-camera.jpg", "p4_camera")

    @routes.post("/device", response_class=PlainTextResponse, dependencies=[Depends(authenticate_device)])
    def report(sample: Sample):
        nonlocal latest, seen, received_at, pending
        with lock:
            now = time.monotonic()
            action = "."
            if (
                pending and pending[1] > now and latest and latest.boot == sample.boot
                and not blocked_action(sample, pending[0])
            ):
                action = pending[0]
            latest, seen, received_at, pending = sample, now, store.now(), None
        return PlainTextResponse(action, headers={"Cache-Control": "no-store"})

    @routes.get("/status")
    def status(user=Depends(actor)):
        with lock:
            now = time.monotonic()
            enabled = bool(device_key())
            online = enabled and latest is not None and now - seen < ONLINE_SECONDS
            can_control = enabled and not demo and user["role"] in ("teacher", "admin")
            queued = pending[0] if pending and pending[1] > now else None
            return {
                "enabled": enabled,
                "can_control": can_control,
                "online": online,
                "received_at": received_at,
                "pending": queued,
                "sample": latest,
                "allowed_actions": [
                    action for action in ACTIONS
                    if (not queued or action == "S") and not blocked_action(latest, action)
                ] if online and can_control else [],
            }

    @routes.post("/control", status_code=202)
    def control(command: Command, background: BackgroundTasks, user=Depends(teacher)):
        nonlocal pending
        if demo or not device_key():
            raise HTTPException(403, "请配置主板密钥和教师密码并启用密码登录")
        action = command.action
        with lock:
            now = time.monotonic()
            if latest is None or now - seen >= ONLINE_SECONDS:
                raise HTTPException(409, "主板离线")
            if action != "S" and pending and pending[1] > now:
                raise HTTPException(409, "上一条命令仍在等待主板领取")
            blocked = blocked_action(latest, action)
            if blocked:
                raise HTTPException(409, blocked)
            pending = (action, now + COMMAND_SECONDS)
        background.add_task(store.log, "鱼菜架请求", f'{user["name"]}请求{ACTIONS[action]}，已排队等待主板领取。')
        return {"queued": True}

    return routes, environment
