cmake_minimum_required(VERSION 3.22)
file(STRINGS VERSION NOTEPAD_VERSION LIMIT_COUNT 1)
project(notepad VERSION ${NOTEPAD_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(notepad
    src/binary.cpp
    src/binarypanel.cpp
    src/main.cpp
    src/mainwindow.cpp
    src/document.h
    src/editor.cpp
    src/findbar.cpp
    src/hexview.cpp
    src/highlighter.cpp
    src/language.cpp
    src/projectindex.cpp
    src/search.cpp
    src/settings.cpp
    src/symbolpicker.cpp
    src/symbols.cpp
    src/textformat.cpp
    src/theme.cpp)
target_compile_definitions(notepad PRIVATE NOTEPAD_VERSION="${NOTEPAD_VERSION}" QT_NO_CAST_FROM_ASCII)
target_compile_options(notepad PRIVATE -Wall -Wextra)
target_link_libraries(notepad PRIVATE Qt6::Widgets)

qt_add_resources(notepad fonts PREFIX "/" FILES fonts/DejaVuSansMono.ttf fonts/DejaVuSansMono-Bold.ttf)
