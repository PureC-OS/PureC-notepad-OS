# Блокнот собирается только под PureC OS.
DIST ?= $(abspath ../PureC-OS-Test-DIST)
JOBS ?= $(shell nproc)

.PHONY: all tests clean

all: build/purec/build.ninja
	cmake --build build/purec -j $(JOBS)

tests: build/purec/build.ninja
	cmake --build build/purec -j $(JOBS) --target notepad-tests

build/purec/build.ninja:
	cmake -G Ninja -S . -B build/purec -DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_TOOLCHAIN_FILE=$(DIST)/mk/sysroot/toolchain-dyn.cmake \
		-DQT_HOST_PATH=/usr -DQT_HOST_PATH_CMAKE_DIR=/usr/lib/cmake

clean:
	rm -rf build
