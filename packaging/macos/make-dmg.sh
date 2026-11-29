#!/usr/bin/env bash
# Builds Vetka-<version>-macos.dmg: a disk image with Vetka.app that is dragged to Applications.
#
# Usage: packaging/macos/make-dmg.sh <build folder> <version> <output folder>
# Needs: the project already built in <build folder>, and macdeployqt of the same Qt on PATH.
set -euo pipefail

build_dir=${1:?build folder}
version=${2:?version}
out_dir=${3:?output folder}

mkdir -p "$out_dir"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT

# Work on a copy, so the build folder stays as the compiler left it.
ditto "$build_dir/bin/vetka.app" "$stage/Vetka.app"

# macdeployqt copies the Qt frameworks and plugins into the bundle. The password helper is a
# second program inside the bundle, so it is named explicitly.
macdeployqt "$stage/Vetka.app" -executable="$stage/Vetka.app/Contents/MacOS/vetka-askpass"

# Changing the bundle breaks the signature the linker made. Apple Silicon refuses to start
# programs without one, so sign again "ad hoc" (no certificate, no identity).
codesign --force --deep --sign - "$stage/Vetka.app"
codesign --verify --deep --strict "$stage/Vetka.app"

ln -s /Applications "$stage/Applications"

# hdiutil sometimes reports "Resource busy" on CI machines; a second try usually works.
dmg="$out_dir/Vetka-$version-macos.dmg"
for attempt in 1 2 3 4 5; do
    if hdiutil create -volname "Vetka" -srcfolder "$stage" -ov -format UDZO "$dmg"; then
        echo "Created $dmg"
        exit 0
    fi
    echo "hdiutil failed (attempt $attempt), trying again"
    sleep 5
done
exit 1
