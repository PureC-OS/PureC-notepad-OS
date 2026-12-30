cmake_minimum_required(VERSION 3.22)
file(STRINGS VERSION NOTEPAD_VERSION LIMIT_COUNT 1)
project(notepad VERSION ${NOTEPAD_VERSION} LANGUAGES C CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "PureC" OR NOT DEFINED PUREC_DIST)
    message(FATAL_ERROR "Notepad builds only for PureC OS, run make")
endif()
# Блокнот ходит в ядро напрямую, номера вызовов лежат в заголовках libc.
get_filename_component(PUREC_LIBC "${PUREC_DIST}/../PureC-LibC" ABSOLUTE)
if(NOT EXISTS "${PUREC_LIBC}/include/purec/abi/kernel/syscall_nr.h")
    message(FATAL_ERROR "PureC-LibC not found in ${PUREC_LIBC}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Из Capstone взяты только нужные процессоры: x86 и ARM64.
set(CAPSTONE_ARCHITECTURE_DEFAULT OFF CACHE BOOL "" FORCE)
set(CAPSTONE_X86_SUPPORT ON CACHE BOOL "" FORCE)
set(CAPSTONE_ARM64_SUPPORT ON CACHE BOOL "" FORCE)
set(CAPSTONE_X86_ATT_DISABLE ON CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF)
set(BUILD_STATIC_LIBS ON)
add_subdirectory(third_party/capstone EXCLUDE_FROM_ALL)

add_subdirectory(third_party/ghidra EXCLUDE_FROM_ALL)

# После Capstone: ему Qt ни к чему.
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets)

# Всё, кроме main.cpp: этими же объектами пользуются тесты.
add_library(notepad_core OBJECT
    src/platform.h
    src/binary.cpp
    src/binarypanel.cpp
    src/mainwindow.cpp
    src/decompiler.cpp
    src/disasmview.cpp
    src/disassembler.cpp
    src/document.h
    src/editor.cpp
    src/findbar.cpp
    src/hexview.cpp
    src/highlighter.cpp
    src/language.cpp
    src/projectindex.cpp
    src/purecfile.cpp
    src/search.cpp
    src/settings.cpp
    src/symbolpicker.cpp
    src/symbols.cpp
    src/textformat.cpp
    src/theme.cpp)
add_executable(notepad src/main.cpp)
add_executable(notepad-tests EXCLUDE_FROM_ALL tests/tests.cpp)
foreach(target notepad_core notepad notepad-tests)
    target_compile_definitions(${target} PRIVATE NOTEPAD_VERSION="${NOTEPAD_VERSION}" QT_NO_CAST_FROM_ASCII)
    target_include_directories(${target} SYSTEM PRIVATE "${PUREC_LIBC}/include")
    target_include_directories(${target} PRIVATE src)
    target_compile_options(${target} PRIVATE -Wall -Wextra)
    target_link_libraries(${target} PRIVATE Qt6::Widgets capstone ghidra_decompiler)
endforeach()
target_link_libraries(notepad PRIVATE notepad_core)
target_link_libraries(notepad-tests PRIVATE notepad_core)

qt_add_resources(notepad fonts PREFIX "/" FILES fonts/DejaVuSansMono.ttf fonts/DejaVuSansMono-Bold.ttf)

file(GLOB SLEIGH_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS third_party/ghidra/languages/*)
foreach(target notepad notepad-tests)
    qt_add_resources(${target} sleigh PREFIX "/sleigh" BASE third_party/ghidra/languages FILES ${SLEIGH_FILES})
endforeach()
