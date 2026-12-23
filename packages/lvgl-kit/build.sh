#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
PACKAGE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
OS_DIR=${ORION_OS_DIR:?ORION_OS_DIR is required}
BUILD_DIR=${BUILD_DIR:-"$ROOT/build/lvgl-kit"}
STAGE_DIR=${1:?package staging directory is required}
SOURCE_DIR="$PACKAGE_DIR/upstream/src"
OBJECT_DIR="$BUILD_DIR/objects"
mkdir -p "$OBJECT_DIR" "$STAGE_DIR/bin" "$STAGE_DIR/include/lvgl/src" "$STAGE_DIR/lib" "$STAGE_DIR/share/licenses/lvgl-kit" "$STAGE_DIR/share/lvgl-kit/applications"
CC=${CC:-clang}
AR=${AR:-ar}
LD=${LD:-ld.lld}
CFLAGS=(--target=x86_64-unknown-none-elf -std=c99 -O2 -w -ffreestanding -fno-stack-protector -fno-pic -fno-pie -fno-builtin -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -DLV_CONF_INCLUDE_SIMPLE -I"$PACKAGE_DIR/config" -I"$PACKAGE_DIR/upstream" -I"$SOURCE_DIR" -I"$OS_DIR/user/libc/include")
OBJECTS=()
while IFS= read -r -d '' SOURCE; do
    RELATIVE=${SOURCE#"$SOURCE_DIR"/}
    OBJECT="$OBJECT_DIR/${RELATIVE//\//_}.o"
    "$CC" "${CFLAGS[@]}" -c "$SOURCE" -o "$OBJECT"
    OBJECTS+=("$OBJECT")
done < <(find "$SOURCE_DIR" -type f -name '*.c' -print0 | sort -z)
ALLOCATOR_OBJECT="$OBJECT_DIR/lvgl_orion_allocator.o"
"$CC" "${CFLAGS[@]}" -c "$PACKAGE_DIR/src/lvgl_orion_allocator.c" -o "$ALLOCATOR_OBJECT"
OBJECTS+=("$ALLOCATOR_OBJECT")
"$AR" rcs "$BUILD_DIR/liblvgl.a" "${OBJECTS[@]}"
PORT_OBJECT="$OBJECT_DIR/lvgl_orion_port.o"
"$CC" "${CFLAGS[@]}" -I"$PACKAGE_DIR/src" -c "$PACKAGE_DIR/src/lvgl_orion_port.c" -o "$PORT_OBJECT"
"$AR" rcs "$BUILD_DIR/liblvgl-orion.a" "$PORT_OBJECT"
WM_OBJECT="$OBJECT_DIR/lvgl_wm.o"
"$CC" "${CFLAGS[@]}" -I"$PACKAGE_DIR/src" -c "$PACKAGE_DIR/src/lvgl_wm.c" -o "$WM_OBJECT"
SESSION_OBJECT="$OBJECT_DIR/lvgl_session.o"
"$CC" "${CFLAGS[@]}" -I"$PACKAGE_DIR/src" -c "$PACKAGE_DIR/src/lvgl_session.c" -o "$SESSION_OBJECT"
"$LD" -nostdlib -static -z max-page-size=0x1000 -T "$OS_DIR/user/user.ld" -o "$STAGE_DIR/bin/lvgl-session" "$OS_DIR/build/user/start.o" "$SESSION_OBJECT" "$WM_OBJECT" "$BUILD_DIR/liblvgl-orion.a" "$BUILD_DIR/liblvgl.a" "$OS_DIR/build/user/libc.o" "$OS_DIR/build/user/mman.o" "$OS_DIR/build/user/malloc.o" "$OS_DIR/build/user/resolver.o"
CLIENT_OBJECT="$OBJECT_DIR/lvgl_window_client.o"
"$CC" "${CFLAGS[@]}" -I"$PACKAGE_DIR/src" -c "$PACKAGE_DIR/src/lvgl_window_client.c" -o "$CLIENT_OBJECT"
"$AR" rcs "$BUILD_DIR/liblvgl-window.a" "$CLIENT_OBJECT"
DEMO_OBJECT="$OBJECT_DIR/lvgl_demo.o"
"$CC" "${CFLAGS[@]}" -I"$PACKAGE_DIR/src" -c "$PACKAGE_DIR/src/lvgl_demo.c" -o "$DEMO_OBJECT"
"$LD" -nostdlib -static -z max-page-size=0x1000 -T "$OS_DIR/user/user.ld" -o "$STAGE_DIR/bin/lvgl-demo" "$OS_DIR/build/user/start.o" "$DEMO_OBJECT" "$BUILD_DIR/liblvgl-window.a" "$BUILD_DIR/liblvgl-orion.a" "$BUILD_DIR/liblvgl.a" "$OS_DIR/build/user/libc.o" "$OS_DIR/build/user/mman.o" "$OS_DIR/build/user/malloc.o" "$OS_DIR/build/user/resolver.o"
"$AR" t "$BUILD_DIR/liblvgl.a" >/dev/null
"$AR" t "$BUILD_DIR/liblvgl-orion.a" >/dev/null
"$AR" t "$BUILD_DIR/liblvgl-window.a" >/dev/null
cp "$BUILD_DIR/liblvgl.a" "$STAGE_DIR/lib/liblvgl.a"
cp "$BUILD_DIR/liblvgl-orion.a" "$STAGE_DIR/lib/liblvgl-orion.a"
cp "$BUILD_DIR/liblvgl-window.a" "$STAGE_DIR/lib/liblvgl-window.a"
cp "$PACKAGE_DIR/src/lvgl_orion.h" "$STAGE_DIR/include/lvgl/lvgl_orion.h"
cp "$PACKAGE_DIR/src/lvgl_window.h" "$STAGE_DIR/include/lvgl/lvgl_window.h"
cp "$PACKAGE_DIR/src/lvgl_window_protocol.h" "$STAGE_DIR/include/lvgl/lvgl_window_protocol.h"
cp "$PACKAGE_DIR/src/lvgl_wm.h" "$STAGE_DIR/include/lvgl/lvgl_wm.h"
cp "$PACKAGE_DIR/share/lvgl-kit/applications/lvgl-demo.desktop" "$STAGE_DIR/share/lvgl-kit/applications/lvgl-demo.desktop"
cp "$PACKAGE_DIR/config/lv_conf.h" "$STAGE_DIR/include/lvgl/lv_conf.h"
cp "$PACKAGE_DIR/config/inttypes.h" "$STAGE_DIR/include/lvgl/inttypes.h"
cp "$PACKAGE_DIR/config/stdint.h" "$STAGE_DIR/include/lvgl/stdint.h"
cp "$PACKAGE_DIR/upstream/lvgl.h" "$STAGE_DIR/include/lvgl/lvgl.h"
cp "$PACKAGE_DIR/upstream/lv_version.h" "$STAGE_DIR/include/lvgl/lv_version.h"
cp "$PACKAGE_DIR/upstream/lvgl_private.h" "$STAGE_DIR/include/lvgl/lvgl_private.h"
while IFS= read -r -d '' HEADER; do
    RELATIVE=${HEADER#"$SOURCE_DIR"/}
    mkdir -p "$STAGE_DIR/include/lvgl/src/$(dirname "$RELATIVE")"
    cp "$HEADER" "$STAGE_DIR/include/lvgl/src/$RELATIVE"
done < <(find "$SOURCE_DIR" -type f -name '*.h' -print0)
cp "$PACKAGE_DIR/LICENSE-LVGL-MIT.txt" "$STAGE_DIR/share/licenses/lvgl-kit/LICENSE-LVGL-MIT.txt"
cp "$PACKAGE_DIR/LICENSE-SPRINTF-MIT.txt" "$STAGE_DIR/share/licenses/lvgl-kit/LICENSE-SPRINTF-MIT.txt"
cp "$PACKAGE_DIR/LICENSE-EXPAT-MIT.txt" "$STAGE_DIR/share/licenses/lvgl-kit/LICENSE-EXPAT-MIT.txt"
cp "$PACKAGE_DIR/UPSTREAM-COPYRIGHTS.md" "$STAGE_DIR/share/licenses/lvgl-kit/UPSTREAM-COPYRIGHTS.md"
cp "$PACKAGE_DIR/UPSTREAM.txt" "$STAGE_DIR/share/licenses/lvgl-kit/UPSTREAM.txt"
cp "$ROOT/LICENSE" "$STAGE_DIR/share/licenses/lvgl-kit/LICENSE-ORIONOS-REPO.txt"
printf 'Built LVGL-Kit 9.4.0 with the standalone desktop and app runtime from c016f72d4c125098287be5e83c0f1abed4706ee5\n'
