"""Run in a temporary database. Set YOLO_MODEL_PATH to also test real CPU inference."""

import io
import os
from pathlib import Path
import sys
import tempfile
import time
import unittest
from types import SimpleNamespace
from unittest.mock import patch

from fastapi.testclient import TestClient
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
scratch = tempfile.TemporaryDirectory(prefix="aqua-camera-test-", ignore_cleanup_errors=True)
os.environ.update(
    HYDRO_DATA_DIR=scratch.name, HYDRO_REAL_ONLY="1", HYDRO_DEMO="0",
    HYDRO_TEACHER_PASSWORD="local-test-teacher", HYDRO_PARENT_PASSWORD="local-test-parent",
    HYDRO_AQUA_DEVICE_KEY="onlyforlocalcameraqa000000",
)

from backend import aquaponics, main, store


CAMERA = "/api/aquaponics/camera"
BOARD_HEADERS = {"X-Device-Key": os.environ["HYDRO_AQUA_DEVICE_KEY"], "Content-Type": "image/jpeg"}


def jpeg(color):
    data = io.BytesIO()
    Image.new("RGB", (160, 120), color).save(data, format="JPEG")
    return data.getvalue()


class AquaponicsCameraTests(unittest.TestCase):
    def setUp(self):
        self.client = TestClient(main.app)
        self.addCleanup(self.client.close)
        with store.db() as db:
            db.execute("DELETE FROM aquaponics_camera_snapshot")
            db.execute("DELETE FROM camera_snapshot")

    def login(self, role="teacher"):
        self.client.post("/api/session", json={"role": role, "password": f"local-test-{role}"}).raise_for_status()

    def upload(self, image):
        response = self.client.post(CAMERA, content=image, headers=BOARD_HEADERS)
        response.raise_for_status()
        return response.json()["sha256"]

    def test_ingress_access_and_latest_image(self):
        self.assertEqual(self.client.get(CAMERA).status_code, 401)
        self.assertEqual(self.client.post(CAMERA, content=jpeg("black")).status_code, 403)
        self.login()
        self.assertFalse(self.client.get(CAMERA).json()["has_photo"])
        old = self.upload(jpeg("black"))
        new_image = jpeg("white")
        new = self.upload(new_image)
        self.assertEqual(self.client.get("/snapshot").status_code, 404)
        self.assertEqual(self.client.get(CAMERA).json()["sha256"], new)
        self.assertEqual(self.client.get(CAMERA + "/image", params={"sha": new}).content, new_image)
        self.assertEqual(self.client.get(CAMERA + "/image", params={"sha": old}).status_code, 409)
        self.assertEqual(self.client.post(CAMERA + "/retain", json={"sha": old}).status_code, 409)
        with store.db() as db:
            db.execute("UPDATE aquaponics_camera_snapshot SET received_at='2000-01-01T00:00:00+00:00'")
        self.assertTrue(self.client.get(CAMERA).json()["stale"])
        self.assertEqual(self.client.get(CAMERA + "/image").status_code, 404)

    def test_retain_uses_original_photo_workflow_and_requires_editor(self):
        sha = self.upload(jpeg("black"))
        self.login("parent")
        self.assertEqual(self.client.post(CAMERA + "/retain", json={"sha": sha}).status_code, 403)
        self.login()
        response = self.client.post(CAMERA + "/retain", json={"sha": sha})
        response.raise_for_status()
        photo = response.json()
        self.assertEqual(photo["device"], "AQUA-P4C6")
        self.assertEqual(photo["capture_source"], "p4_camera")
        self.assertEqual(self.client.get(photo["url"]).headers["content-type"], "image/jpeg")
        if os.getenv("YOLO_MODEL_PATH"):
            result = self.client.post("/api/recognitions", json={"photo_id": photo["id"]})
            result.raise_for_status()
            record = result.json()
            self.assertEqual(record["mode"], "yolo")
            self.assertEqual(record["device"], "AQUA-P4C6")
            self.assertEqual(record["detections"], [])
            self.assertEqual(self.client.get(record["annotated"]).status_code, 200)

    def test_file_upload_scopes_photos_to_the_rack(self):
        files = {"file": ("plants.jpg", jpeg("green"), "image/jpeg")}
        self.login("parent")
        self.assertEqual(self.client.post("/api/aquaponics/photos", files=files).status_code, 403)
        self.login()
        photo = self.client.post("/api/aquaponics/photos", files=files)
        photo.raise_for_status()
        self.assertEqual(photo.json()["device"], "AQUA-P4C6")
        self.assertEqual(photo.json()["capture_source"], "upload")
        self.assertEqual(self.client.get(photo.json()["url"]).status_code, 200)

    def test_history_records_sources_and_excludes_simulated_ph(self):
        root = "/api/aquaponics/history"
        self.assertEqual(self.client.get(root).status_code, 401)
        self.login("parent")
        fake_time = int(time.time()) - 240
        sample = dict(
            boot=706, protocol=2, upper=60.0, lower=70.0, temp0=23.1, temp1=24.2,
            tempMapped=True, tdsMv=1280.0, valid=False, ready=True, mode=5, pump=0,
            air=False, fault=0, ph=6.8, phSource="simulated",
        )
        clock = SimpleNamespace(time=lambda: fake_time, monotonic=time.monotonic)
        headers = {"X-Device-Key": BOARD_HEADERS["X-Device-Key"]}
        with patch.object(aquaponics, "time", clock):
            self.client.post("/api/aquaponics/device", json=sample, headers=headers).raise_for_status()
            self.client.post("/api/aquaponics/device", json=sample, headers=headers).raise_for_status()
            fake_time += 30
            actual = sample | dict(valid=True, mode=0, ph=7.1, phSource="measured")
            self.client.post("/api/aquaponics/device", json=actual, headers=headers).raise_for_status()
            fake_time += 30
            invalid = actual | dict(valid=False, ph=None, phSource="unavailable")
            self.client.post("/api/aquaponics/device", json=invalid, headers=headers).raise_for_status()
            history = self.client.get(root, params={"window": "1h"}).json()
            rows = [row for row in history["samples"] if row["boot"] == 706]
            self.assertEqual(history["step_seconds"], 30)
            self.assertEqual([row["levelSource"] for row in rows], ["estimated", "measured", "unavailable"])
            self.assertEqual([row["ph"] for row in rows], [None, 7.1, None])
            self.assertEqual([row["upperLevel"] for row in rows], [60, 60, None])
            self.assertEqual(rows[0]["tdsMv"], 1280)
            response = self.client.get(root + ".csv", params={"window": "1h"})
            self.assertIn("attachment", response.headers["content-disposition"])
            self.assertIn("levelSource", response.text)
            self.assertIn("measured", response.text)

    def test_simulated_and_measured_ph_require_an_explicit_source(self):
        self.login()
        sample = dict(
            boot=1, upper=60, lower=70, temp0=23.2, temp1=24.1, tdsMv=None,
            valid=True, ready=False, mode=1, pump=0, air=False, fault=0,
        )

        def send(**values):
            return self.client.post(
                "/api/aquaponics/device", json={**sample, **values},
                headers={"X-Device-Key": BOARD_HEADERS["X-Device-Key"]},
            )

        self.assertEqual(send().text, ".")  # Firmware from before the pH update.
        self.assertEqual(send(ph=6.8).status_code, 422)
        self.assertEqual(send(phSource="measured").status_code, 422)
        self.assertEqual(send(ph=6.8, phSource="simulated", tempMapped=True).text, ".")
        state = self.client.get("/api/aquaponics/status").json()["sample"]
        self.assertEqual((state["ph"], state["phSource"], state["tempMapped"]), (6.8, "simulated", True))
        self.assertEqual(send(ph=7.1, phSource="measured").text, ".")
        self.assertEqual(self.client.get("/api/aquaponics/status").json()["sample"]["phSource"], "measured")

    def test_controls_require_matching_firmware_and_recheck_water_at_delivery(self):
        key = {"X-Device-Key": BOARD_HEADERS["X-Device-Key"]}
        self.login()
        sample = dict(
            boot=80, upper=60, lower=70, temp0=None, temp1=None, tdsMv=None,
            valid=True, ready=True, mode=1, pump=0, air=False, fault=0,
        )

        def report(**values):
            response = self.client.post("/api/aquaponics/device", json=sample | values, headers=key)
            response.raise_for_status()
            return response.text

        def request(action):
            return self.client.post("/api/aquaponics/control", json={"action": action, "confirmed": True})

        report()
        self.assertEqual(request("O").status_code, 409)
        sample.update(protocol=2, upperWet=True, lowerWet=True, led="off", cameraState="psram_error")
        report()
        self.assertEqual(request("O").status_code, 202)
        self.assertEqual(report(lowerWet=False), ".")
        self.assertEqual(request("O").status_code, 409)
        report(lowerWet=False, ready=False, valid=False)
        self.assertEqual(request("N").status_code, 202)
        self.assertEqual(report(ready=False, valid=False), "N")
        self.assertEqual(request("A").status_code, 409)
        report()
        self.assertEqual(request("A").status_code, 202)
        self.assertEqual(request("S").status_code, 202)
        self.assertEqual(report(), "S")
        self.assertEqual(request("R").status_code, 202)
        self.assertEqual(report(boot=81), ".")
        state = self.client.get("/api/aquaponics/status").json()
        self.assertIn("B", state["allowed_actions"])
        self.assertEqual(state["sample"]["cameraState"], "psram_error")
        activity = self.client.get("/api/aquaponics/activity").json()
        self.assertEqual([(row["action"], row["state"]) for row in activity[:5]],
                         [("R", "blocked"), ("S", "dispatched"), ("A", "superseded"),
                          ("N", "dispatched"), ("O", "blocked")])
        self.login("parent")
        self.assertEqual(self.client.get("/api/aquaponics/activity").json(), [])
        self.assertEqual(self.client.get("/api/aquaponics/status").json()["allowed_actions"], [])

    def test_timed_circulation_accepts_cycle_commands_and_rechecks_mode(self):
        self.login()
        sample = dict(
            boot=92, protocol=2, upper=0.0, lower=0.0, temp0=None, temp1=None, tdsMv=None,
            valid=False, ready=True, mode=5, pump=0, air=False, fault=0,
            upperWet=False, lowerWet=False,
        )

        def report(**values):
            response = self.client.post("/api/aquaponics/device", json=sample | values, headers={
                "X-Device-Key": BOARD_HEADERS["X-Device-Key"],
            })
            response.raise_for_status()
            return response.text

        def request(action):
            return self.client.post("/api/aquaponics/control", json={"action": action, "confirmed": True})

        report()
        self.assertEqual(self.client.get("/api/aquaponics/status").json()["allowed_actions"], ["A", "S", "O", "B"])
        for action in ("A", "O", "B"):
            self.assertEqual(request(action).status_code, 202)
            self.assertEqual(report(), action)
        for action in ("L", "R", "X"):
            self.assertEqual(request(action).status_code, 409)
        self.assertEqual(request("A").status_code, 202)
        self.assertEqual(report(mode=1), ".")
        report(ready=False)
        self.assertEqual(request("A").status_code, 409)
        report()
        self.assertEqual(request("O").status_code, 202)
        self.assertEqual(request("S").status_code, 202)
        self.assertEqual(report(), "S")


if __name__ == "__main__":
    unittest.main()
