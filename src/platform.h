// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Блокнот живёт только на PureC OS. Чужая система получает по роже прямо от компилятора.
// Каждый файл в src подключает это первым, до Qt: иначе человек увидит сто ошибок про Qt, а не причину.

#pragma once

// Сначала чужие, потом свой: -D__purec__ руками под Linux тоже не прокатит.
#if defined(__linux__) || defined(__ANDROID__) || defined(_WIN32) || defined(__CYGWIN__) || defined(__MSYS__) \
    || defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) \
    || defined(__DragonFly__) || defined(__sun) || defined(__HAIKU__) || defined(__EMSCRIPTEN__)
#error "PureC Notepad builds only for PureC OS. Linux, Windows, macOS and others are not supported."
#endif

#ifndef __purec__
#error "PureC Notepad builds only for PureC OS. Use the PureC OS toolchain: run make."
#endif

// Номера вызовов ядра берём из нашей libc. Своих копий тут нет и быть не должно.
#include <purec/abi/kernel/syscall_nr.h>

#include <cstdint>

#if !defined(SYS_FD_OPEN) || !defined(SYS_FD_READ) || !defined(SYS_FD_SEEK) || !defined(SYS_UNAME)
#error "This is not the PureC OS libc."
#endif
