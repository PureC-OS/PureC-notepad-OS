# PureC Notepad

Text and hex editor for PureC OS. C++20 and Qt 6.

## What it does

- Tabs, file tree, recent files, the last session comes back on start.
- Syntax highlighting: C/C++, assembly, Rust, Python, Shell, Makefile, CMake, config files, JSON.
- Six themes and a settings window.
- Autosave after a pause in typing. Hex edits are only saved by hand.
- Go to definition, `#include` and symbol list for the whole open folder.
- Find and replace with regex, all matches on the screen are highlighted.
- Keeps the encoding (UTF-8, UTF-16, windows-1251) and line endings of the file.
- Hex editor that does not load the whole file into memory. Can show bits instead of hex.
- ELF and PE: sections, symbols, strings, imports and the entry point, a click jumps to the bytes.
- Disassembler for x86, x86-64 and ARM64: function names, strings, jump arrows, links. Uses Capstone, see `third_party/capstone`.
- Pseudo-C for whole functions, made by the Ghidra decompiler, see `third_party/ghidra`.
- Binary files open in hex on their own.

## Keys

| Key | Action |
|---|---|
| Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S, Ctrl+W | New, open, save, save as, close tab |
| Ctrl+F, Ctrl+H, F3, Shift+F3 | Find, replace, next, previous |
| Ctrl+G | Go to line, in hex go to offset (`0x1E0`), address (`@0x401000`) or name (`main`) |
| F12 or Ctrl+click | Go to definition or open the include |
| Alt+Left, Alt+Right | Back, forward |
| Ctrl+Shift+O, Ctrl+T | Symbols in file, in folder |
| Ctrl+, | Settings |
| Ctrl+D, Ctrl+Shift+K, Alt+Up, Alt+Down | Duplicate, delete, move line |
| Ctrl+/ | Toggle comment |
| F4 | Switch between text and hex |
| F5 | Disassembly |
| Enter or double click in disassembly | Follow the call, jump or data |
| F7 | Pseudo-C, F12 or Ctrl+click opens the called function |
| F6 | Bits instead of hex |
| Alt+Z | Word wrap |
| Tab in hex | Switch between bytes and letters |

In hex search `48 83 E4` and `0x4883E4` are bytes, `"72"` in quotes is text.

## Build

```bash
make
```

It builds only for PureC OS and needs the Qt sysroot from PureC-OS-Test-DIST. The result is in `build/purec/notepad`.

## Tests and releases

`make tests` builds `build/purec/notepad-tests`, it runs on PureC OS only. CI builds the package, boots PureC OS in QEMU and runs the tests there. After a push to `main` with a new number in `VERSION` and a matching section in `CHANGELOG.md` it signs the package and makes a release. `keys/notepad.pub` is the public key.

## Plans

Call graphs.
