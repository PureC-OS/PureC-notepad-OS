#!/usr/bin/env bash
# Грузит образ с тестами в QEMU без окна, ждёт выключения и смотрит результат в логе ядра.
# run-tests.sh образ.iso лог.txt
set -euo pipefail
iso="$1" log="$2"
accel=tcg
[[ -w /dev/kvm ]] && accel=kvm
rm -f "${log}"
timeout "${TEST_TIMEOUT:-600}" qemu-system-x86_64 -accel "${accel}" -cpu max -smp 2 -m 2048 -cdrom "${iso}" -boot d \
    -display none -no-reboot -net none -serial "file:${log}" || echo "qemu stopped with code $?"
sed -n '/ok   \|FAIL\|passed$\|notepad-tests exit\|cannot write/p' "${log}" || true
grep -q 'notepad-tests exit 0' "${log}" || { echo "tests failed or did not finish, end of the log:"; tail -40 "${log}"; exit 1; }
