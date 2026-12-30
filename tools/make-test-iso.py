#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 pablaofficeal, PureC OS
# Дописывает тесты в образ PureC OS: программу, Qt, службу, которая всё запускает, и выключение после неё.
# make-test-iso.py SDK build/purec/notepad-tests выход.iso
import os
import subprocess
import sys
import tempfile

RUN = """#!/bin/sh
export HOME=/tmp
/usr/bin/notepad-tests > /tmp/notepad-tests.log 2>&1
code=$?
cat /tmp/notepad-tests.log > /dev/kmsg
echo "notepad-tests exit $code" > /dev/kmsg
sync
/sbin/poweroff
"""
UNIT = """[Unit]
Description=Notepad tests
After=sysinit.target

[Service]
Type=oneshot
ExecStart=/bin/sh /usr/lib/notepad-tests/run.sh

[Install]
WantedBy=multi-user.target
"""


def entry(name, data, mode, number):
    raw = name.encode() + b"\0"
    fields = [number, mode, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(raw), 0]
    out = b"070701" + b"".join(b"%08X" % f for f in fields) + raw
    out += b"\0" * (-len(out) % 4)
    return out + data + b"\0" * (-len(data) % 4)


def entries(archive):
    """Куски cpio до TRAILER, как есть."""
    at = 0
    while True:
        assert archive[at:at + 6] == b"070701", "initramfs is not a newc cpio"
        size, length = int(archive[at + 54:at + 62], 16), int(archive[at + 94:at + 102], 16)
        name = archive[at + 110:at + 110 + length - 1].decode()
        body = at + 110 + length
        body += -body % 4
        if name == "TRAILER!!!":
            return archive[:at]
        at = body + size
        at += -at % 4


def libraries(sdk):
    lib = os.path.join(sdk, "PureC-OS-Test-DIST", "bin", "lib")
    sysroot = os.path.join(sdk, "PureC-OS-Test-DIST", "bin", "sysroot-dyn", "usr", "lib")
    for name in ("libpurec.so.2", "libm.so.6", "ld-purec.so.1", "libc++.so.1", "libc++abi.so.1", "libunwind.so.1"):
        yield "lib/" + name, os.path.join(lib, name)
    for name in sorted(os.listdir(sysroot)):
        # Загрузчик ищет по короткому имени вида libz.so.1, остальное ему не нужно.
        if ".so." in name and name.split(".so.")[1].isdigit():
            yield "usr/lib/" + name, os.path.join(sysroot, name)
    plugin = os.path.join("qt6", "plugins", "platforms", "libqoffscreen.so")
    yield "usr/lib/" + plugin, os.path.join(sysroot, plugin)


def main():
    sdk, program, out = sys.argv[1:4]
    iso = os.path.join(sdk, "purec.iso")
    with tempfile.TemporaryDirectory() as work:
        old = os.path.join(work, "old.cpio")
        subprocess.run(["xorriso", "-osirrox", "on", "-indev", iso, "-extract", "/boot/initramfs.cpio", old,
                        "-extract", "/limine.conf", os.path.join(work, "limine.conf")], check=True, capture_output=True)
        new = {"usr/bin/notepad-tests": (open(program, "rb").read(), 0o100755),
               "usr/lib/notepad-tests/run.sh": (RUN.encode(), 0o100755),
               "usr/lib/init/system/notepad-tests.service": (UNIT.encode(), 0o100644),
               "usr/lib/init/system/multi-user.target.wants/notepad-tests.service": (UNIT.encode(), 0o100644)}
        for name, path in libraries(sdk):
            new[name] = (open(path, "rb").read(), 0o100755)
        # В образе своя libc, постарше. Дописанное позже не перекроет её, поэтому прежние записи выкидываем.
        archive, kept, at = entries(open(old, "rb").read()), [], 0
        while at < len(archive):
            size, length = int(archive[at + 54:at + 62], 16), int(archive[at + 94:at + 102], 16)
            name = archive[at + 110:at + 110 + length - 1].decode()
            end = at + 110 + length
            end += -end % 4
            end += size
            end += -end % 4
            if name not in new:
                kept.append(archive[at:end])
            at = end
        initramfs = os.path.join(work, "initramfs.cpio")
        with open(initramfs, "wb") as f:
            f.writelines(kept)
            for number, (name, (data, mode)) in enumerate(new.items()):
                f.write(entry(name, data, mode, 900000 + number))
            f.write(entry("TRAILER!!!", b"", 0, 0))
        conf = open(os.path.join(work, "limine.conf")).read().replace("timeout: 10", "timeout: 0")
        with open(os.path.join(work, "limine.conf"), "w") as f:
            f.write(conf)
        if os.path.exists(out):
            os.unlink(out)
        # Разметку под флешку xorriso перенести не может и жалуется, а с CD образ грузится и так.
        subprocess.run(["xorriso", "-return_with", "FAILURE", "32", "-indev", iso, "-outdev", out, "-boot_image", "any", "replay",
                        "-update", initramfs, "/boot/initramfs.cpio", "-update", os.path.join(work, "limine.conf"), "/limine.conf",
                        "-update", os.path.join(work, "limine.conf"), "/boot/limine/limine.conf"], check=True, capture_output=True)
    print(out, os.path.getsize(out) >> 20, "MiB")


main()
