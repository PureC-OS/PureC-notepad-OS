# PureC Notepad

Text and hex editor for PureC OS. C++20 and Qt 6.

## What it does

- Tabs, file tree, recent files, the last session comes back on start.
- Syntax highlighting: C/C++, assembly, Rust, Python, Shell, Makefile, CMake, config files, JSON.
- Find and replace with regex, all matches on the screen are highlighted.
- Keeps the encoding (UTF-8, UTF-16, windows-1251) and line endings of the file.
- Hex editor that does not load the whole file into memory. Can show bits instead of hex.
- Binary files open in hex on their own.

## Keys

| Key | Action |
|---|---|
| Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S, Ctrl+W | New, open, save, save as, close tab |
| Ctrl+F, Ctrl+H, F3, Shift+F3 | Find, replace, next, previous |
| Ctrl+G | Go to line, in hex go to offset (`0x1E0`) |
| Ctrl+D, Ctrl+Shift+K, Alt+Up, Alt+Down | Duplicate, delete, move line |
| Ctrl+/ | Toggle comment |
| F4 | Switch between text and hex |
| F6 | Bits instead of hex |
| Alt+Z | Word wrap |
| Tab in hex | Switch between bytes and letters |

In hex search `48 83 E4` and `0x4883E4` are bytes, `"72"` in quotes is text.

## Build

```bash
make   # for PureC OS, needs the Qt sysroot from PureC-OS-Test-DIST
```

The result is in `build/purec/notepad`.

## Plans

ELF and PE viewer, disassembler, pseudo-C.
