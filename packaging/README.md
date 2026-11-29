# Packaging

CI builds a ready-to-use package on every run. Open the run on GitHub (Actions tab) and look
under "Artifacts":

| System | File | How to use it |
| --- | --- | --- |
| Windows | `Vetka-<version>-windows-x64-setup.exe` | Installer. Adds a Start menu entry and an uninstaller. |
| Windows | `Vetka-<version>-windows-x64.zip` | Portable. Unzip anywhere and start `vetka.exe`. |
| macOS | `Vetka-<version>-macos.dmg` | Open it and drag Vetka to Applications. Runs on Apple Silicon and Intel, macOS 13 or newer. |
| Linux | `Vetka-<version>-linux-x86_64.AppImage` | `chmod +x` the file and start it. Needs a distribution from 2024 or newer (glibc 2.39). |

Git itself is not included; Vetka uses the `git` that is installed on the computer.

Pushing a tag such as `v0.1.0` additionally creates a draft release on GitHub with all four
files attached. The version in the file names comes from `project(Vetka VERSION ...)` in the
top-level `CMakeLists.txt`.

## The packages are not signed yet

Until code signing is set up, the systems warn about downloaded programs:

- Windows: SmartScreen shows "Windows protected your PC". Choose "More info", then "Run anyway".
- macOS: the first start is blocked. Open System Settings, "Privacy & Security", and choose
  "Open Anyway" next to the message about Vetka. Or run once in Terminal:
  `xattr -dr com.apple.quarantine /Applications/Vetka.app`

## Building a package by hand

Build the project first (see the top-level README), then:

Windows, in the "x64 Native Tools Command Prompt", with Qt's `bin` folder on `PATH`:

```bat
cmake --install build --config Release --prefix dist\Vetka
windeployqt --release --no-translations --no-compiler-runtime dist\Vetka\vetka.exe dist\Vetka\vetka-askpass.exe
"C:\Program Files (x86)\Inno Setup 6\ISCC.exe" /DAppVersion=0.1.0 packaging\windows\vetka.iss
```

macOS, with Qt's `bin` folder on `PATH`:

```sh
bash packaging/macos/make-dmg.sh build 0.1.0 dist
```

Linux:

```sh
bash packaging/linux/make-appimage.sh build 0.1.0 dist
```
