"""Run from the built ESP-IDF project. No physical devices are opened."""
import argparse
import os
from pathlib import Path
import selectors
import signal
import subprocess
import tempfile
import time

MARKERS = {
    "keyboard": b"keyboard: In-memory press and disconnect passed; no radio or USB transport",
    "central-profile": b"profile: SC-only configuration and synthetic link checks passed; radio not started",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("flash", type=Path, help="Merged flash including bootloader and partition table")
    parser.add_argument("--project", choices=MARKERS, default="keyboard")
    args = parser.parse_args()
    marker = MARKERS[args.project]
    with tempfile.TemporaryDirectory() as work:
        cmd = ["idf.py", "qemu", "--flash-file", str(args.flash.resolve(strict=True)),
               "--efuse-file", f"{work}/efuse.bin", "--qemu-extra-args=-nic none -snapshot"]
        proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, start_new_session=True)
        output = bytearray()
        deadline = time.monotonic() + 45
        try:
            with selectors.DefaultSelector() as selector:
                selector.register(proc.stdout, selectors.EVENT_READ)
                while (remaining := deadline - time.monotonic()) > 0 and selector.select(remaining):
                    chunk = os.read(proc.stdout.fileno(), 8192)
                    if not chunk:
                        break
                    output.extend(chunk)
                    if marker in output:
                        print(output.decode(errors="replace"), flush=True)
                        return
                    if len(output) > 1024 * 1024:
                        break
            raise SystemExit(f"No application marker (launcher rc={proc.poll()}):\n" +
                             output[-8192:].decode(errors="replace"))
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
                try:
                    proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait()
            proc.stdin.close()
            proc.stdout.close()


if __name__ == "__main__":
    main()
