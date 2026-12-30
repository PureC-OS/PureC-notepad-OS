# Декомпилятор Ghidra 12.2 как статическая библиотека. Исходники не правлены, взяты только нужные файлы.
# Файлы .sla в languages/ собраны из описаний Ghidra её же компилятором sleigh_opt.
find_package(ZLIB REQUIRED)
file(GLOB GHIDRA_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/decompile/*.cc)
add_library(ghidra_decompiler STATIC EXCLUDE_FROM_ALL ${GHIDRA_SOURCES})
target_include_directories(ghidra_decompiler SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/decompile)
target_compile_options(ghidra_decompiler PRIVATE -w -O2)
target_link_libraries(ghidra_decompiler PUBLIC ZLIB::ZLIB)
