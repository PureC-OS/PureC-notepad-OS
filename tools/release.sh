#!/usr/bin/env bash
# Подписывает пакет, который прошёл тесты, и выкладывает его в релиз. Запускает только CI.
# release.sh тег. Ключ приходит в SIGNING_KEY, на диск ложится во временный файл.
set -euo pipefail
cd "$(dirname "$0")/.."
tag="$1" version="$(cat VERSION)"
[[ -n "${SIGNING_KEY:-}" ]] || { echo "no NOTEPAD_SIGNING_KEY secret" >&2; exit 1; }
packages=(dist/notepad-"${version}"-*.pkg.tar.gz)
[[ ${#packages[@]} == 1 && -f "${packages[0]}" ]] || { echo "expected one package of ${version}" >&2; exit 1; }
work="$(mktemp -d)"
trap 'rm -rf "${work:?}"' EXIT
(umask 077; printf '%s\n' "${SIGNING_KEY}" > "${work}/key.pem")
unset SIGNING_KEY
python3 tools/sign.py "${work}/key.pem" keys/notepad.pub "${packages[0]}"
awk -v v="${version}" '/^## / { on = ($2 == v); next } on' CHANGELOG.md > "${work}/notes.md"
grep -q '[^[:space:]]' "${work}/notes.md" || { echo "no '## ${version}' in CHANGELOG.md" >&2; exit 1; }
gh release create "${tag}" --target "${GITHUB_SHA}" --title "PureC Notepad ${version}" --notes-file "${work}/notes.md" \
    "${packages[0]}" "${packages[0]}.sig"
