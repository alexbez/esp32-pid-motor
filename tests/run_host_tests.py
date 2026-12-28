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
        for name in ("pid", "autotune", "storage", "status_led", "firmware"):
            binary = Path(directory) / name
            print(f"Building and running {name} tests", flush=True)
            subprocess.run(compiler + flags + [str(root / "tests" / f"test_{name}.cpp"),
                                              "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
