# Changelog

New versions go on top. The release notes are taken from here: the section must be named `## VERSION`.

## 1.0.4

- Tests that run on a real PureC OS kernel, and a CI that builds, tests, signs and releases the package.
- The package is signed with its own key, `keys/notepad.pub`. The key is good for this package only.
- Rewritten from scratch in C++20 and Qt 6: tabs, file tree, syntax highlighting, six themes, settings, autosave, session restore.
- Go to definition, `#include` and symbol lists for the open folder.
- Hex editor that does not load the whole file, bits instead of hex, search by bytes and text.
- ELF and PE: sections, symbols, strings, imports, entry point.
- Disassembler for x86, x86-64 and ARM64 (Capstone), pseudo-C (Ghidra).
- Builds and runs only on PureC OS. `make host` is gone.
- Saving keeps the permissions of the file, it used to leave 600.
- A broken `.exe` with endless names no longer hangs the parser.

## 1.0.3

- Last release of the old notepad, before the rewrite.
