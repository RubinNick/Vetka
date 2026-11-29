# Vetka

A cross-platform desktop Git client for Windows, macOS and Linux, built with Qt.

Vetka (ветка) means "branch". The project is at its first milestone: the foundations are in
place, the everyday features are not there yet.

## What works today

- A new tab page with a searchable list of your repositories. Each row shows the current
  branch and how many files are changed or new. Add a folder, or scan a folder to find every
  repository below it.
- Repository tabs. A tab shows the current branch and the number of pending changes. Open tabs
  and the window size come back on the next start.
- A background runner that drives the installed `git`, with one queue per repository:
  changes run one at a time, reads run side by side, and anything can be cancelled.
- Prompts from git and ssh (passwords, key passphrases, unknown host keys) arrive as dialogs
  in the app, through the small `vetka-askpass` helper.
- A light and a dark theme. View > Theme switches between System, Light and Dark, and the
  choice is remembered.

## Requirements

- Git 2.40 or newer, on the `PATH`
- Qt 6.4 or newer (6.10 recommended), with the Widgets module
- CMake 3.21 or newer and a C++20 compiler

## Download

CI builds an installer for Windows, a disk image for macOS and an AppImage for Linux on every
run. See [packaging/README.md](packaging/README.md) for where to find them and how to start
them while they are not signed yet.

## Build

### Windows

1. Install Visual Studio 2022 with the "Desktop development with C++" workload.
2. Install Qt 6.10 with the Qt Online Installer and select the "MSVC 2022 64-bit" component.
3. In the "x64 Native Tools Command Prompt for VS 2022":

```bat
cmake -S . -B build -DCMAKE_PREFIX_PATH=C:\Qt\6.10.1\msvc2022_64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
C:\Qt\6.10.1\msvc2022_64\bin\windeployqt.exe build\bin\Release\vetka.exe
build\bin\Release\vetka.exe
```

Adjust the Qt path to the version you installed. `windeployqt` copies the Qt DLLs next to the
program, so it starts by double-click.

### macOS

```sh
brew install qt cmake
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
ctest --test-dir build --output-on-failure
open build/bin/vetka.app
```

### Linux (Ubuntu 24.04 shown)

```sh
sudo apt install build-essential cmake qt6-base-dev libgl1-mesa-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/bin/vetka
```

## Layout

| Folder | Contents |
| --- | --- |
| `src/core` | All Git logic, no UI code: git runner, operation queue, parsers, prompt broker |
| `src/app` | The Qt Widgets application |
| `src/askpass` | Helper program that git and ssh start when they need an answer |
| `resources` | App icon in every format, Windows resource file, Linux launcher entry |
| `tests` | Tests that run real git against temporary repositories |

## Roadmap

- **M0 Foundations** (in progress): project skeleton, git runner, prompts, CI on three systems
- **M1 First usable version**: repository list, history graph, staging, diff, commit, branches,
  fetch, pull and push
- **M2 Accounts and SSH**: multiple accounts, per-account keys and identity, choice of SSH client
- **M3 Everyday power**: merge, rebase, stash, tags, hunk staging, search, blame
- **M4 Polish and release**: signed installers, auto-update, interactive rebase

## License

MIT. See [LICENSE](LICENSE).
