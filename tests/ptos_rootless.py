#!/usr/bin/env python3
"""Verify ParaMac windows and a native GEM peer on the pTOS QEMU scanout."""

import argparse
import json
from pathlib import Path
import re
import runpy
import shutil
import signal
import subprocess
import tempfile
import time

from ptos_headless import qemu_command
from rootless_guest import write_window_application


def run(target, kernel, executor, work, screenshot=None):
    stage = work / "stage"
    stage.mkdir()
    disk, serial = work / "disk.img", work / "serial.log"
    capture = work / "screen.ppm"
    qemu_log = work / "qemu.log"
    qemu = qemu_command(target, kernel, stage, work, disk, serial, graphics=True) + ["-qmp", "stdio"]
    command = runpy.run_path(str(kernel / "tools/test-cdis-scene.py"))["command"]
    shutil.copytree(kernel / "obj/ldso/runtime/GEMSYS", stage / "GEMSYS")
    shutil.copyfile(kernel / "obj/paramac-scene.tos", stage / "EMUCON.TOS")
    shutil.copyfile(executor, stage / "PARAMAC.PRG")
    write_window_application(stage / "WINDOWS.BIN")
    subprocess.run(["sh", kernel / "tools/mkhdisk.sh", disk, "33554432", *sorted(stage.iterdir())],
                   check=True)

    def log():
        return serial.read_text(errors="replace") if serial.exists() else ""

    with qemu_log.open("w") as stderr, subprocess.Popen(
            qemu, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=stderr, text=True) as process:
        def wait(predicate, seconds=15):
            deadline = time.monotonic() + seconds
            while time.monotonic() < deadline:
                output = log()
                if process.poll() is not None or any(word in output for word in
                        ("ParaMac scene FAIL", "process fault:", "panic:")):
                    break
                if predicate(output):
                    return
                time.sleep(0.06)
            raise RuntimeError(f"Native scene did not reach the expected state\n{log()}\n"
                               + qemu_log.read_text(errors="replace"))

        def colours(*points):
            command(process, "screendump", filename=str(capture), format="ppm")
            with capture.open("rb") as ppm:
                assert ppm.readline().strip() == b"P6"
                width, height = map(int, ppm.readline().split())
                assert ppm.readline().strip() == b"255"
                pixels = ppm.read()
            return {point: tuple(pixels[3 * (point[1] * width + point[0]):][:3])
                    for point in points if point[0] < width and point[1] < height}

        red, blue = (255, 0, 0), (0, 0, 255)
        red_only, gem_only, all_three = (83, 91), (181, 145), (231, 183)
        blue_only, moved, last = (388, 212), (359, 333), (426, 376)
        patch, moved_patch = (300, 215), (390, 348)
        green = lambda pixel: pixel and pixel[1] > 100 and max(pixel[0], pixel[2]) < 40

        def scene(number, green_overlap=False, **checks):
            def at_stage(output):
                stages = re.findall(r"^\s*SysBeep\(\s*(\d+)\s*\)", output, re.MULTILINE)
                if not stages or int(stages[-1]) != number:
                    return False
                pixels = colours(red_only, gem_only, all_three, blue_only, moved, last, patch, moved_patch)
                return (pixels.get(red_only) == red and green(pixels.get(gem_only))
                        and (not green_overlap or green(pixels.get(all_three)))
                        and (not checks.get("original") or pixels.get(patch) == red)
                        and (not checks.get("moved") or pixels.get(moved_patch) == red)
                        and all(pixels.get(point) == blue if expected else pixels.get(point) != blue
                                for point, expected in ((all_three, checks.get("overlap", False)),
                                                        (blue_only, checks.get("original", False)),
                                                        (moved, checks.get("moved", False)),
                                                        (last, checks.get("moved", False)))))
            wait(at_stage)
            print(f"{target}: window scene stage {number} verified", flush=True)

        try:
            assert "QMP" in json.loads(process.stdout.readline())
            command(process, "qmp_capabilities")
            wait(lambda output: "ParaMac scene: GEM ready" in output, seconds=45)
            scene(11, green_overlap=True)
            scene(12, overlap=True, original=True)
            if screenshot:
                shutil.copyfile(capture, screenshot)
            scene(13, green_overlap=True)
            scene(14, overlap=True, original=True)
            scene(15, green_overlap=True, moved=True)
            scene(16, green_overlap=True)
            wait(lambda output: "ParaMac scene: guest exited" in output
                 and (pixels := colours(red_only, gem_only)).get(red_only) != red
                 and green(pixels.get(gem_only)))
            wait(lambda output: "ParaMac scene: GEM exited" in output
                 and not green(colours(gem_only).get(gem_only)))
        except (RuntimeError, TimeoutError) as error:
            raise RuntimeError(f"{target}: {error}\n{qemu_log.read_text(errors='replace')}") from error
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
    print(f"{target}: native GEM and two independent ParaMac windows passed all lifecycle checks")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=("x32", "arm"))
    parser.add_argument("kernel", type=Path)
    parser.add_argument("executor", type=Path)
    parser.add_argument("--screenshot", type=Path, help="save the interleaved scene as a PPM image")
    args = parser.parse_args()

    def timeout(signum, frame):
        raise TimeoutError("Timed out waiting for the QEMU monitor")

    signal.signal(signal.SIGALRM, timeout)
    signal.alarm(120)
    with tempfile.TemporaryDirectory(prefix="paramac-rootless-") as directory:
        run(args.target, args.kernel.resolve(), args.executor.resolve(), Path(directory), args.screenshot)
