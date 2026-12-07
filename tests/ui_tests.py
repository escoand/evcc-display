"""Real LVGL/SDL render and pointer tests on an isolated Xvfb display."""
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest

from api_tests import MockEvcc, serve

BINARY = None


def pixel(path, x, y):
    data = pathlib.Path(path).read_bytes()
    if data[:2] != b"BM":
        raise AssertionError("Not a BMP screenshot")
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bits = struct.unpack_from("<H", data, 28)[0]
    if (width, abs(height)) != (800, 480) or bits not in (24, 32):
        raise AssertionError(f"Unexpected image {width}x{height}, {bits}bpp")
    row = height - 1 - y if height > 0 else y
    stride = ((width * bits + 31) // 32) * 4
    index = offset + row * stride + x * (bits // 8)
    blue, green, red = data[index:index + 3]
    return red, green, blue


class UiTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.directory = pathlib.Path(self.temp.name)

    def tearDown(self):
        self.temp.cleanup()

    def run_demo(self, scenario, click=None, font_directory=None):
        image = self.directory / f"{scenario}.bmp"
        process = subprocess.Popen(
            [BINARY, "--demo", "--demo-state", scenario,
             "--run-for", "2", "--screenshot", str(image)],
            env={**os.environ, **({"EVCC_FONT_DIR": str(font_directory)} if font_directory else {})},
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, cwd=self.directory,
        )
        try:
            if click is not None:
                time.sleep(0.65)
                for position in click if isinstance(click, list) else [click]:
                    subprocess.run(["xdotool", "mousemove", "--sync", str(position), "430",
                                    "mousedown", "1"], check=True)
                    time.sleep(0.12)
                    subprocess.run(["xdotool", "mouseup", "1"], check=True)
                    time.sleep(0.25)
            stdout, stderr = process.communicate(timeout=8)
            self.assertEqual(process.returncode, 0, stdout + stderr)
            self.assertNotRegex(stdout + stderr, r"\[(?:Warn|Error)\]")
            self.assertIn("Display ready: 800x480", stderr)
            self.assertTrue(image.exists())
            self.assertEqual(pixel(image, 0, 0), (1, 3, 34))
            self.assertEqual(pixel(image, 30, 180), (1, 3, 34))
            self.assertEqual(pixel(image, 28, 356), (21, 22, 48))
            self.assertEqual(pixel(image, 25, 325), (1, 3, 34))
            self.assertEqual(pixel(image, 25, 255), (1, 3, 34))
            return image
        finally:
            if process.poll() is None:
                process.terminate()
                process.communicate(timeout=5)

    def test_charging_smart_and_fast_pointer_change(self):
        smart = self.run_demo("charging", font_directory=pathlib.Path(BINARY).parent / "fonts")
        self.assertEqual(pixel(smart, 42, 420), (255, 255, 255))
        fast = self.run_demo("charging", click=660)
        self.assertEqual(pixel(fast, 554, 420), (255, 255, 255))
        self.assertNotEqual(pixel(fast, 42, 420), (255, 255, 255))

    def test_idle_waiting_and_offline_render_distinctly(self):
        images = [self.run_demo(scenario).read_bytes() for scenario in ("idle", "waiting", "offline")]
        self.assertEqual(len(set(images)), 3)
        self.assertNotEqual(pixel(self.directory / "offline.bmp", 42, 420), (255, 255, 255))

    def test_slow_and_smart_mode_callbacks(self):
        slow = self.run_demo("charging", click=400)
        self.assertEqual(pixel(slow, 298, 420), (255, 255, 255))
        self.assertNotEqual(pixel(slow, 42, 420), (255, 255, 255))
        smart = self.run_demo("charging", click=[400, 140])
        self.assertEqual(pixel(smart, 42, 420), (255, 255, 255))
        self.assertNotEqual(pixel(smart, 298, 420), (255, 255, 255))

    def test_live_touch_command_and_network_recovery(self):
        mock = MockEvcc()
        image = self.directory / "live.bmp"
        with serve(mock) as url:
            process = subprocess.Popen(
                [BINARY, "--url", url, "--run-for", "9", "--screenshot", str(image)],
                env={**os.environ, "EVCC_API_KEY": "test-token"},
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
            )
            try:
                time.sleep(0.7)
                subprocess.run(["xdotool", "mousemove", "--sync", "660", "430",
                                "mousedown", "1"], check=True)
                time.sleep(0.12)
                subprocess.run(["xdotool", "mouseup", "1"], check=True)
                deadline = time.monotonic() + 2
                while mock.state["loadpoints"][0]["mode"] != "now" and time.monotonic() < deadline:
                    time.sleep(0.05)
                self.assertEqual(mock.state["loadpoints"][0]["mode"], "now")
                mock.get_failure = True
                time.sleep(3.3)
                mock.get_failure = False
                stdout, stderr = process.communicate(timeout=12)
                self.assertEqual(process.returncode, 0, stdout + stderr)
                self.assertIn("evcc HTTP 500", stderr)
                self.assertIn("connection recovered", stderr)
                self.assertEqual(pixel(image, 554, 420), (255, 255, 255))
            finally:
                if process.poll() is None:
                    process.terminate()
                    process.communicate(timeout=5)

    def test_cli_errors_are_explicit(self):
        result = subprocess.run([BINARY, "--loadpoint", "0"], capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("positive integer", result.stderr)

    def test_missing_and_corrupt_fonts_fail_explicitly(self):
        source = pathlib.Path(BINARY).parent / "fonts"
        for problem in ("missing", "corrupt"):
            with self.subTest(problem=problem):
                directory = self.directory / problem
                shutil.copytree(source, directory)
                font = directory / "Montserrat-Bold.ttf"
                if problem == "missing":
                    font.unlink()
                else:
                    font.write_bytes(b"not a font")
                result = subprocess.run(
                    [BINARY, "--demo", "--run-for", "1"],
                    env={**os.environ, "EVCC_FONT_DIR": str(directory)},
                    cwd=self.directory, capture_output=True, text=True, timeout=8,
                )
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn("Unable to load font: " + str(font), result.stderr)
                self.assertNotIn("Display ready:", result.stderr)

    def test_rejected_touch_command_keeps_confirmed_mode(self):
        mock = MockEvcc()
        mock.failure = "/api/loadpoints/1/mode/now"
        image = self.directory / "rejected.bmp"
        with serve(mock) as url:
            process = subprocess.Popen(
                [BINARY, "--url", url, "--run-for", "3", "--screenshot", str(image)],
                env={**os.environ, "EVCC_API_KEY": "test-token"},
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
            )
            try:
                time.sleep(0.7)
                subprocess.run(["xdotool", "mousemove", "--sync", "660", "430",
                                "mousedown", "1"], check=True)
                time.sleep(0.12)
                subprocess.run(["xdotool", "mouseup", "1"], check=True)
                stdout, stderr = process.communicate(timeout=9)
                self.assertEqual(process.returncode, 0, stdout + stderr)
                self.assertIn("Mode change failed: evcc HTTP 500", stderr)
                self.assertEqual(pixel(image, 42, 420), (255, 255, 255))
                self.assertNotEqual(pixel(image, 554, 420), (255, 255, 255))
            finally:
                if process.poll() is None:
                    process.terminate()
                    process.communicate(timeout=5)


if __name__ == "__main__":
    BINARY = str(pathlib.Path(sys.argv.pop(1)).resolve())
    if "EVCC_UI_XVFB" not in os.environ:
        result = subprocess.run(
            ["xvfb-run", "-a", "-s", "-screen 0 800x480x24",
             sys.executable, __file__, BINARY],
            env={**os.environ, "EVCC_UI_XVFB": "1"}, check=False,
        )
        sys.exit(result.returncode)
    unittest.main()
