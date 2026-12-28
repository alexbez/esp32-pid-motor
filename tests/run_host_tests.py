#!/usr/bin/env python3
"""Build and run host control tests without PlatformIO or ESP32 hardware."""

import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true",
                        help="enable AddressSanitizer and UndefinedBehaviorSanitizer")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    compiler = shlex.split(os.environ.get("CXX", "c++"))
    flags = ["-std=c++11", "-Wall", "-Wextra", "-Werror",
             f"-I{root / 'include'}", f"-I{root / 'tests' / 'fakes'}"]
    if args.sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-g"]
    with tempfile.TemporaryDirectory(prefix="esp32-control-tests-") as directory:
        suites = [
            ("pid", "pid", []), ("autotune", "autotune", []),
            ("storage", "storage", []), ("status_led", "status_led", []),
            ("dashboard", "dashboard", []), ("pinmap", "pinmap", []),
            ("pinmap_lilygo", "pinmap", ["-DMOTOR_TDISPLAY_S3=1"]),
            ("pinmap_st7735", "pinmap", ["-DMOTOR_ST7735=1"]),
            ("firmware", "firmware", []),
            ("firmware_lilygo", "firmware", ["-DMOTOR_TDISPLAY_S3=1"]),
            ("firmware_st7735", "firmware", ["-DMOTOR_ST7735=1"]),
            ("display_worker", "display_worker", ["-DMOTOR_TDISPLAY_S3=1"]),
            ("display_worker_st7735", "display_worker", ["-DMOTOR_ST7735=1"]),
        ]
        for name, source, extra_flags in suites:
            binary = Path(directory) / name
            print(f"Building and running {name} tests", flush=True)
            subprocess.run(compiler + flags + extra_flags +
                           [str(root / "tests" / f"test_{source}.cpp"),
                            "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
