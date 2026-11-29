#!/usr/bin/env bash
# Builds Vetka-<version>-linux-x86_64.AppImage: one file that holds Vetka, its password helper
# and the Qt libraries, and runs on most Linux desktops without installing anything.
#
# Usage: packaging/linux/make-appimage.sh <build folder> <version> <output folder>
# Needs: the project already built in <build folder>, plus curl. qmake of the Qt that was used
# for the build must be on PATH, or its full path given in the QMAKE variable.
set -euo pipefail

build_dir=$(realpath "${1:?build folder}")
version=${2:?version}
out_dir=${3:?output folder}
source_dir=$(cd "$(dirname "$0")/../.." && pwd)

mkdir -p "$out_dir"
out_dir=$(realpath "$out_dir")
work_dir=$(mktemp -d)
trap 'rm -rf "$work_dir"' EXIT
cd "$work_dir"

# linuxdeploy copies the program and every library it needs into a folder ("AppDir");
# its Qt plugin adds the Qt plugins (window system, image formats, styles).
base=https://github.com/linuxdeploy
curl -fsSL --retry 3 -o linuxdeploy \
    "$base/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"
curl -fsSL --retry 3 -o linuxdeploy-plugin-qt \
    "$base/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"
chmod +x linuxdeploy linuxdeploy-plugin-qt

# The tools are AppImages themselves. This lets them run where FUSE is missing (CI, containers).
export APPIMAGE_EXTRACT_AND_RUN=1
export PATH="$work_dir:$PATH"
export QMAKE=${QMAKE:-$(command -v qmake6 || command -v qmake)}
export LINUXDEPLOY_OUTPUT_VERSION=$version
export OUTPUT="$out_dir/Vetka-$version-linux-x86_64.AppImage"

linuxdeploy --appdir AppDir \
    --executable "$build_dir/bin/vetka" \
    --executable "$build_dir/bin/vetka-askpass" \
    --desktop-file "$source_dir/resources/vetka.desktop" \
    --icon-file "$source_dir/resources/icons/vetka.svg" \
    --plugin qt \
    --output appimage

echo "Created $OUTPUT"
