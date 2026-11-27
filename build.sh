#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
BUILD_DIR=${BUILD_DIR:-"$ROOT/build"}
ORION_OS_REMOTE=${ORION_OS_REMOTE:-"https://github.com/antoniokiddev90/OrionOS.git"}
HOST_BIN="$BUILD_DIR/orionos/build/host/bin"
OS_DIR="$BUILD_DIR/orionos"
STAGE_DIR="$BUILD_DIR/stage"
mkdir -p "$BUILD_DIR"
rm -rf "$OS_DIR" "$STAGE_DIR"
if [[ -n "${ORION_OS_SOURCE:-}" ]]; then
    mkdir -p "$OS_DIR"
    tar -C "$ORION_OS_SOURCE" --exclude=.git --exclude=build --exclude='*.o' --exclude='*.iso' -cf - . | tar -C "$OS_DIR" -xf -
else
    git clone --depth 1 "$ORION_OS_REMOTE" "$OS_DIR"
fi
make -C "$OS_DIR" LINUX=1
make -C "$OS_DIR" build/user/start.o build/user/libc.o build/user/mman.o build/user/malloc.o build/user/resolver.o
mkdir -p "$ROOT/repository/packages"
rm -f "$ROOT/repository/packages/"*.tar
: > "$ROOT/repository/index"
for PACKAGE_DIR in "$ROOT"/packages/*; do
    [[ -d "$PACKAGE_DIR" ]] || continue
    NAME=$(basename "$PACKAGE_DIR")
    CONFIG="$PACKAGE_DIR/pkg.cfg"
    if [[ ! -f "$CONFIG" ]]; then
        printf 'Package metadata is missing: %s\n' "$NAME" >&2
        exit 1
    fi
    PACKAGE_STAGE="$STAGE_DIR/$NAME"
    mkdir -p "$PACKAGE_STAGE"
    cp "$CONFIG" "$PACKAGE_STAGE/pkg.cfg"
    if [[ "$NAME" == tinycc ]]; then
        ORION_OS_DIR="$OS_DIR" BUILD_DIR="$BUILD_DIR/tinycc" bash "$ROOT/toolchain/tinycc/build.sh"
        cp -a "$BUILD_DIR/tinycc/orionos/package/." "$PACKAGE_STAGE/"
    else
        SOURCE="$PACKAGE_DIR/src/$NAME.c"
        if [[ ! -f "$SOURCE" ]]; then
            printf 'Package source is missing: %s\n' "$NAME" >&2
            exit 1
        fi
        cat "$ROOT/include/orion.h" "$SOURCE" > "$BUILD_DIR/$NAME.c"
        "$HOST_BIN/orion-cc" -nostart -T "$OS_DIR/user/user.ld" -o "$BUILD_DIR/$NAME.elf" "$BUILD_DIR/$NAME.c" "$OS_DIR/build/user/start.o" "$OS_DIR/build/user/libc.o" "$OS_DIR/build/user/mman.o" "$OS_DIR/build/user/malloc.o" "$OS_DIR/build/user/resolver.o"
        mkdir -p "$PACKAGE_STAGE/bin" "$PACKAGE_STAGE/share/licenses/$NAME"
        cp "$BUILD_DIR/$NAME.elf" "$PACKAGE_STAGE/bin/$NAME"
        chmod 0755 "$PACKAGE_STAGE/bin/$NAME"
        cp "$ROOT/LICENSE" "$PACKAGE_STAGE/share/licenses/$NAME/LICENSE"
    fi
    find "$PACKAGE_STAGE" -type d -exec chmod 0755 {} +
    find "$PACKAGE_STAGE" -type f -exec chmod 0644 {} +
    if [[ "$NAME" == tinycc ]]; then
        chmod 0755 "$PACKAGE_STAGE/bin/tcc"
    elif [[ -f "$PACKAGE_STAGE/bin/$NAME" ]]; then
        chmod 0755 "$PACKAGE_STAGE/bin/$NAME"
    fi
    VERSION=$(sed -n 's/^version=//p' "$CONFIG" | head -n 1)
    if [[ -z "$VERSION" ]]; then
        printf 'Package version is missing: %s\n' "$NAME" >&2
        exit 1
    fi
    ARCHIVE="$ROOT/repository/packages/$NAME-$VERSION.tar"
    if [[ "$NAME" == tinycc ]]; then
        tar --format=ustar --owner=0 --group=0 --numeric-owner -cf "$ARCHIVE" -C "$PACKAGE_STAGE" pkg.cfg bin usr
    else
        tar --format=ustar --owner=0 --group=0 --numeric-owner -cf "$ARCHIVE" -C "$PACKAGE_STAGE" pkg.cfg "bin/$NAME" "share/licenses/$NAME/LICENSE"
    fi
    ARCHIVE_SIZE=$(stat -c '%s' "$ARCHIVE")
    if (( ARCHIVE_SIZE > 600000 )); then
        printf 'Package archive exceeds the OrionOS limit: %s (%s bytes)\n' "$NAME" "$ARCHIVE_SIZE" >&2
        exit 1
    fi
    printf '%s %s packages/%s-%s.tar\n' "$NAME" "$VERSION" "$NAME" "$VERSION" >> "$ROOT/repository/index"
    printf 'Built %s %s (%s bytes)\n' "$NAME" "$VERSION" "$ARCHIVE_SIZE"
done
cp "$ROOT/repository/index" "$ROOT/repository/index.txt"
printf 'Package index written to %s\n' "$ROOT/repository/index"
