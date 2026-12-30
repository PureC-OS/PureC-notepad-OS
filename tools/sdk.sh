#!/usr/bin/env bash
# Складывает в один архив всё, чем блокнот собирается и проверяется: Qt, libc, обёртки clang, pkg и образ PureC OS.
# Запускать на машине, где собран PureC-OS-Test-DIST. Архив уходит в релиз, оттуда его берёт CI.
# sdk.sh образ.iso куда.tar.zst
set -euo pipefail
iso="$(realpath "$1")" out="$(realpath -m "$2")"
cd "$(dirname "$0")/.."
DIST="$(realpath "${DIST:-../PureC-OS-Test-DIST}")" root="$(realpath "${DIST}/..")"
stage="$(mktemp -d)"
trap 'rm -rf "${stage:?}"' EXIT
dist="${stage}/sdk/PureC-OS-Test-DIST" lib="${DIST}/bin/sysroot-dyn/usr/lib"
mkdir -p "${dist}/mk" "${dist}/bin/lib" "${dist}/bin/cxx-stage-pic" "${dist}/bin/sysroot-dyn/usr/"{lib/cmake,include} \
    "${stage}/sdk/"{PureC-LibC,mk,tools}
cp -r "${DIST}/mk/"{sysroot,cross} "${dist}/mk/"
cp -r "${DIST}/bin/cxx-stage-pic/include" "${dist}/bin/cxx-stage-pic/"
cp -a "${DIST}/bin/lib/"{libpurec.so*,libm.so*,ld-purec.so.1,libc++.so.1,libc++abi.so.1,libunwind.so.1,crt0-pic.o} "${dist}/bin/lib/"
cp -r "${DIST}/bin/sysroot-dyn/usr/include/qt6" "${dist}/bin/sysroot-dyn/usr/include/"
cp "${DIST}/bin/sysroot-dyn/usr/include/"{zlib,zconf}.h "${dist}/bin/sysroot-dyn/usr/include/"
cp -a "${lib}"/{libQt6*.so*,qt6} "${lib}"/lib{z,brotlicommon,brotlidec,expat,png16,jpeg,freetype,harfbuzz,fontconfig,icudata,icuuc,icui18n}.so* \
    "${dist}/bin/sysroot-dyn/usr/lib/"
cp -r "${lib}/cmake/"Qt6* "${dist}/bin/sysroot-dyn/usr/lib/cmake/"
cp -r "${DIST}/bin/sysroot-dyn/usr/mkspecs" "${dist}/bin/sysroot-dyn/usr/"
cp -r "${root}/PureC-LibC/include" "${stage}/sdk/PureC-LibC/"
cp -r "${root}/mk/pkg" "${stage}/sdk/mk/"
cp "${root}/linker-userspace-pie-interp.ld" "${stage}/sdk/"
cp "$(x86_64-elf-gcc -print-libgcc-file-name)" "${stage}/sdk/tools/libgcc.a"
# Обёртке от GCC нужен только путь к libgcc, ради него тащить весь компилятор незачем.
printf '#!/bin/sh\necho "$(dirname "$(readlink -f "$0")")/libgcc.a"\n' > "${stage}/sdk/tools/x86_64-elf-gcc"
chmod 755 "${stage}/sdk/tools/x86_64-elf-gcc"
cp "${iso}" "${stage}/sdk/purec.iso"
find "${stage}/sdk" -name __pycache__ -prune -exec rm -r {} +
mkdir -p "$(dirname "${out}")"
tar -C "${stage}" --sort=name --owner=0 --group=0 --numeric-owner -c sdk | zstd -19 -T0 -q -f -o "${out}"
ls -l "${out}"
