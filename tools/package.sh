#!/usr/bin/env bash
# Собирает пакет для pkg в папку dist. Нужен готовый build/purec/notepad.
# package.sh [номер сборки]. Ключ в NOTEPAD_KEY (путь к .pem): без него пакет выйдет без подписи.
set -euo pipefail
cd "$(dirname "$0")/.."
DIST="$(realpath "${DIST:-../PureC-OS-Test-DIST}")"
tools="${DIST}/../mk/pkg"
version="$(cat VERSION)-${1:-1}"
mkdir -p dist build/package
llvm-strip --strip-unneeded -o build/package/notepad build/purec/notepad
file="dist/$(python3 "${tools}/mkpkg.py" --name notepad --version "${version}" -o dist \
    --desc "Text and hex editor with a disassembler and pseudo-C" \
    --depend "libc>=1.1.0-9" --depend libcxx --depend zlib --depend qt6 \
    --file usr/bin/notepad=build/package/notepad \
    --file usr/share/applications/notepad.desktop=notepad.desktop)"
[[ -z "${NOTEPAD_KEY:-}" ]] || python3 tools/sign.py "${NOTEPAD_KEY}" keys/notepad.pub "${file}"
echo "${file}"
