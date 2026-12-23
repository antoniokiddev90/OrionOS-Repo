#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
PACKAGE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
OS_DIR=${ORION_OS_DIR:?ORION_OS_DIR is required}
BUILD_DIR=${BUILD_DIR:-"$ROOT/build/lvgl-apps"}
LVGL_KIT_BUILD_DIR=${LVGL_KIT_BUILD_DIR:-"$ROOT/build/lvgl-kit"}
STAGE_DIR=${1:?package staging directory is required}
KIT_DIR="$ROOT/packages/lvgl-kit"
CC=${CC:-clang}
LD=${LD:-ld.lld}
for library in liblvgl-window.a liblvgl-orion.a liblvgl.a; do
    if [[ ! -f "$LVGL_KIT_BUILD_DIR/$library" ]]; then
        printf 'LVGL-Kit library is missing: %s\n' "$LVGL_KIT_BUILD_DIR/$library" >&2
        exit 1
    fi
done
mkdir -p "$BUILD_DIR" "$STAGE_DIR/bin" "$STAGE_DIR/share/lvgl-kit/applications" "$STAGE_DIR/share/licenses/lvgl-apps"
CFLAGS=(--target=x86_64-unknown-none-elf -std=c99 -O2 -w -ffreestanding -fno-stack-protector -fno-pic -fno-pie -fno-builtin -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -DLV_CONF_INCLUDE_SIMPLE -I"$KIT_DIR/config" -I"$KIT_DIR/upstream" -I"$KIT_DIR/src" -I"$OS_DIR/user/libc/include")
LIBRARIES=("$LVGL_KIT_BUILD_DIR/liblvgl-window.a" "$LVGL_KIT_BUILD_DIR/liblvgl-orion.a" "$LVGL_KIT_BUILD_DIR/liblvgl.a" "$OS_DIR/build/user/libc.o" "$OS_DIR/build/user/mman.o" "$OS_DIR/build/user/malloc.o" "$OS_DIR/build/user/resolver.o")
compile_application() {
    local name=$1
    local source="$PACKAGE_DIR/src/$name.c"
    local object="$BUILD_DIR/$name.o"
    "$CC" "${CFLAGS[@]}" -c "$source" -o "$object"
    "$LD" -nostdlib -static -z max-page-size=0x1000 -T "$OS_DIR/user/user.ld" -o "$STAGE_DIR/bin/$name" "$OS_DIR/build/user/start.o" "$object" "${LIBRARIES[@]}"
    chmod 0755 "$STAGE_DIR/bin/$name"
}
compile_application lvgl-terminal
compile_application lvgl-files
compile_application lvgl-calculator
cp "$PACKAGE_DIR/share/lvgl-kit/applications/lvgl-terminal.desktop" "$STAGE_DIR/share/lvgl-kit/applications/lvgl-terminal.desktop"
cp "$PACKAGE_DIR/share/lvgl-kit/applications/lvgl-files.desktop" "$STAGE_DIR/share/lvgl-kit/applications/lvgl-files.desktop"
cp "$PACKAGE_DIR/share/lvgl-kit/applications/lvgl-calculator.desktop" "$STAGE_DIR/share/lvgl-kit/applications/lvgl-calculator.desktop"
cp "$ROOT/LICENSE" "$STAGE_DIR/share/licenses/lvgl-apps/LICENSE-ORIONOS-REPO.txt"
printf 'Built LVGL Apps: terminal, files, calculator\n'
