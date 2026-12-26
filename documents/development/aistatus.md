# AI status

**Version 1.2 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Read this first. It is for whoever picks the project up.

## What it is

An emulator of the Commodore Plus/4 (the 264) for the Olimex ESP32-P4-PC, and for the PC with SDL3. Everything works but what is in `../limits.md`. It follows the reference design, `/aux/systems/common/reference.md`, which isn't in this repository, since 25th December 2026.

## Where things are

| | |
| --- | --- |
| `source/plus4` | The application : options, the ROMs, keys, menu, settings |
| `source/components/plus4` | The machine : memory, keyboard, cartridges, starting programs, running in real time |
| `source/components/ted`, `cpu7501` | The TED, and the CPU |
| `source/components/drives`, `tape` | The SD2IECs with their fast loaders, and the datasette |
| `source/components/debugger` | The debugger |
| `hardware.md`, `sources.md` | What is known of a real one, and where everything came from |
| `plans.md`, `history.md` | The plan it was first made to, and how each stage went. Their paths and keys are from before the reference design |
| `disks` | Programs to test with. Not committed |

## Working rules

- **The board is shared.** Use it only when the owner says so for that time, and as `/aux/systems/board.md` says. `make compile` is always all right.
- **Commit at the end of each stage, and push it** : `github.md`.
- Build for the PC and the board, and run `tests.md`, before each commit.
- Change a document in the same commit as what it describes. Take things out of `todo.md` when they are done.
- VICE is read for facts and run to compare with, never copied.
