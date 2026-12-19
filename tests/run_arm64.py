"""Boot ephemeral ARM64 Linux tests in QEMU using an in-memory root and no network."""
import argparse
import os
from pathlib import Path
import re
import secrets
import shlex
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent


class Cpio:
    """Linux initramfs in newc format."""
    def __init__(self):
        self.payload = bytearray()
        self.names = set()

    def add(self, name, data=b"", mode=0o100755, major=0, minor=0):
        if name in self.names:
            if mode & 0o40000:
                return
            raise ValueError(f"Reserved or duplicate initramfs path: {name}")
        self.names.add(name)
        name = name.encode("utf-8") + b"\0"
        fields = (len(self.names), mode, 0, 0, 1, 0, len(data), 0, 0,
                  major, minor, len(name), 0)
        self.payload += b"070701" + b"".join(b"%08x" % x for x in fields)
        self.payload += name
        self.payload += b"\0" * (-len(self.payload) % 4)
        self.payload += data
        self.payload += b"\0" * (-len(self.payload) % 4)


def build(args, marker):
    a = Cpio()
    for dirname in "bin sbin proc sys dev tmp run etc root data system system/bin".split():
        a.add(dirname, mode=0o40755)
    a.add("dev/console", mode=0o20600, major=5, minor=1)
    a.add("dev/null", mode=0o20666, major=1, minor=3)
    a.add("bin/busybox", args.busybox.read_bytes())
    a.add("system/bin/sh", b"/bin/busybox", mode=0o120777)
    if args.root:
        root = args.root.resolve(strict=True)
        if not root.is_dir():
            raise ValueError(f"Not a directory: {root}")
        for path in sorted(root.rglob("*")):
            if path.is_symlink() or (hasattr(path, "is_junction") and path.is_junction()):
                raise ValueError(f"Use symlinks in the guest script, not the input tree: {path}")
            name = path.relative_to(root).as_posix()
            if path.is_dir():
                a.add(name, mode=0o40755)
            else:
                a.add(name, path.read_bytes())
    if args.program:
        a.add("fixture", args.program.read_bytes())
        cmd = shlex.join(["/fixture", *args.args])
    else:
        script = (args.script.read_bytes().replace(b"\r\n", b"\n")
                  if args.script else b"set -e\nuname -a\necho 'ARM64 BusyBox OK'\n")
        a.add("test.sh", script)
        cmd = shlex.join(["/bin/sh", "/test.sh", *args.args])
    init = f"""#!/bin/busybox sh
export PATH=/bin:/sbin:/system/bin HOME=/root TMPDIR=/tmp
/bin/busybox --install -s /bin
mount -t proc proc /proc || exit 1
{'' if args.no_sysfs else 'mount -t sysfs sysfs /sys || exit 1'}
mount -t devtmpfs devtmpfs /dev || exit 1
mkdir -p /dev/pts /dev/shm
mount -t devpts devpts /dev/pts
chmod 1777 /tmp
echo {marker}-START
{cmd}
status=$?
printf '\\n{marker}-END=%d\\n' "$status"
poweroff -f
"""
    a.add("init", init.encode())
    a.add("TRAILER!!!", mode=0)
    return a.payload


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, help="copy additional files under / within the VM")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--script", type=Path, help="run a host-supplied test script under BusyBox sh")
    group.add_argument("--exec", dest="program", type=Path, help="run an ARM64 static Linux ELF")
    parser.add_argument("--timeout", type=float, default=60, help="wall clock seconds")
    parser.add_argument("--no-sysfs", action="store_true", help="leave /sys as a mock directory")
    parser.add_argument("--kernel", type=Path, default=HERE / "Image")
    parser.add_argument("--busybox", type=Path, default=HERE / "busybox")
    parser.add_argument("--qemu", default=str(HERE / "qemu/qemu-system-aarch64.exe"))
    parser.add_argument("--log", type=Path, help="store the full serial boot log")
    parser.add_argument("args", nargs="*", help="guest program arguments (use -- first)")
    args = parser.parse_args()
    qemu = shutil.which(args.qemu)
    if not qemu:
        parser.error("Provide --qemu /path/to/qemu-system-aarch64")
    marker = "ARMTEST-" + secrets.token_hex(8)
    with tempfile.TemporaryDirectory(prefix="ramfs-", dir=HERE) as tmp:
        archive = Path(tmp) / "root.cpio"
        archive.write_bytes(build(args, marker))
        command = [
            str(Path(qemu).resolve()), "-machine", "virt", "-cpu", "max", "-accel", "tcg",
            "-m", "512", "-smp", "2", "-nodefaults", "-nic", "none", "-display", "none",
            "-serial", "stdio", "-monitor", "none", "-no-reboot",
            "-kernel", str(args.kernel.resolve()), "-initrd", str(archive),
            "-append", "console=ttyAMA0 rdinit=/init panic=-1 quiet random.trust_cpu=on",
        ]
        try:
            proc = subprocess.run(command, cwd=HERE, stdin=subprocess.DEVNULL,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  timeout=args.timeout,
                                  creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0)
            out = proc.stdout
        except subprocess.TimeoutExpired as e:
            sys.stdout.buffer.write(e.output or b"")
            print(f"VM timeout after {args.timeout}s", file=sys.stderr)
            return 124
    raw = out.replace(b"\r\n", b"\n")
    if args.log:
        args.log.write_bytes(raw)
    m = re.search(rb"%s-START\n(.*?)\n%s-END=(\d+)\n" % ((marker.encode(),) * 2), raw, re.S)
    if not m or proc.returncode:
        sys.stdout.buffer.write(raw)
        print(f"VM exited without valid test result (QEMU exit {proc.returncode})", file=sys.stderr)
        return 125
    sys.stdout.buffer.write(m[1])
    return int(m[2])


if __name__ == "__main__":
    sys.exit(main())
