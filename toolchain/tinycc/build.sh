#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
REPO_ROOT=$(cd "$SCRIPT_DIR/../.." && pwd)
SOURCE_DIR="$SCRIPT_DIR/upstream"
BUILD_ROOT=${BUILD_DIR:-"$REPO_ROOT/build/tinycc"}
HOST_CC=${HOST_CC:-gcc}
HOST_AR=${HOST_AR:-ar}
TARGET_CC=${TARGET_CC:-gcc}
TARGET_LD=${TARGET_LD:-ld.lld}
JOBS=${JOBS:-2}
OS_DIR=${ORION_OS_DIR:-"$REPO_ROOT/build/orionos"}

case "$(uname -m)" in
    x86_64|amd64) ;;
    *) printf 'TinyCC OrionOS runtime requires an x86_64 build host\n' >&2; exit 1 ;;
esac

if [[ ! -f "$OS_DIR/user/user.ld" || ! -f "$OS_DIR/build/user/libc.o" ]]; then
    printf 'OrionOS build artifacts are required: %s\n' "$OS_DIR" >&2
    exit 1
fi

mkdir -p "$BUILD_ROOT"
BUILD_ROOT=$(cd "$BUILD_ROOT" && pwd)
if [[ "$BUILD_ROOT" == "$REPO_ROOT" || "$BUILD_ROOT" == "$SCRIPT_DIR" || "$BUILD_ROOT" == "$SOURCE_DIR" ]]; then
    printf 'Build directory must not overlap the source tree\n' >&2
    exit 1
fi

UPSTREAM_BUILD="$BUILD_ROOT/upstream"
TARGET_DIR="$BUILD_ROOT/orionos"
rm -rf "$UPSTREAM_BUILD" "$TARGET_DIR"
mkdir -p "$UPSTREAM_BUILD" "$TARGET_DIR/obj" "$TARGET_DIR/lib" "$TARGET_DIR/package"
cp -a "$SOURCE_DIR/." "$UPSTREAM_BUILD/"
patch -d "$UPSTREAM_BUILD" -p1 < "$SCRIPT_DIR/patches/0001-fix-static-linker-execstack-initialization.patch"
patch -d "$UPSTREAM_BUILD" -p1 < "$SCRIPT_DIR/patches/0002-orionos-static-exec.patch"
patch -d "$UPSTREAM_BUILD" -p1 < "$SCRIPT_DIR/patches/0003-orionos-x87-float-abi.patch"
(
    cd "$UPSTREAM_BUILD"
    ./configure --prefix="$BUILD_ROOT/host" --cc="$HOST_CC" --ar="$HOST_AR" --config-backtrace=no --config-bcheck=no --disable-rpath
    make -j"$JOBS" GITHASH=upstream@772dc70 GITMODF= tcc libtcc1.a
)

HOST_TCC="$UPSTREAM_BUILD/tcc"
OBJECT_DIR="$TARGET_DIR/obj"

build_runtime_object() {
    local source=$1
    local object=$2
    "$HOST_TCC" -nostdinc -m64 -B"$UPSTREAM_BUILD" -c -o "$OBJECT_DIR/$object" "$source"
}

build_runtime_object "$SOURCE_DIR/lib/libtcc1.c" libtcc1.o
build_runtime_object "$SOURCE_DIR/lib/builtin.c" builtin.o
build_runtime_object "$SOURCE_DIR/lib/stdatomic.c" stdatomic.o
build_runtime_object "$SOURCE_DIR/lib/atomic.S" atomic.o
build_runtime_object "$SOURCE_DIR/lib/alloca.S" alloca.o
build_runtime_object "$SOURCE_DIR/lib/va_list.c" va_list.o
build_runtime_object "$SOURCE_DIR/lib/dsohandle.c" dsohandle.o
build_runtime_object "$SCRIPT_DIR/port/abort.c" abort.o

"$HOST_TCC" -ar rcs "$TARGET_DIR/lib/libtcc1.a" \
    "$OBJECT_DIR/libtcc1.o" \
    "$OBJECT_DIR/builtin.o" \
    "$OBJECT_DIR/atomic.o" \
    "$OBJECT_DIR/stdatomic.o" \
    "$OBJECT_DIR/alloca.o" \
    "$OBJECT_DIR/va_list.o" \
    "$OBJECT_DIR/dsohandle.o" \
    "$OBJECT_DIR/abort.o"

if ! readelf -h "$OBJECT_DIR/libtcc1.o" | grep -q 'Machine:.*X86-64'; then
    printf 'Runtime object is not an x86_64 ELF object\n' >&2
    exit 1
fi

mapfile -t UNDEFINED_SYMBOLS < <(nm -u "$TARGET_DIR/lib/libtcc1.a" | awk 'NF >= 2 { print $NF }' | sort -u)
mapfile -t DEFINED_SYMBOLS < <(nm -g --defined-only "$TARGET_DIR/lib/libtcc1.a" | awk 'NF >= 2 && $NF !~ /:$/ { print $NF }' | sort -u)
mapfile -t EXTERNAL_SYMBOLS < <(comm -23 <(printf '%s\n' "${UNDEFINED_SYMBOLS[@]}") <(printf '%s\n' "${DEFINED_SYMBOLS[@]}"))
for symbol in "${EXTERNAL_SYMBOLS[@]}"; do
    if [[ "$symbol" != memcpy ]]; then
        printf 'Unexpected external runtime symbol: %s\n' "$symbol" >&2
        exit 1
    fi
done

TARGET_FLAGS=(
    -std=gnu11 -Os -ffreestanding -fno-pie -fno-pic -fno-stack-protector -fno-builtin
    -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -ffunction-sections -fdata-sections -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
    -DCONFIG_TCC_STATIC=1 -DCONFIG_TCC_BACKTRACE=0 -DCONFIG_TCC_BCHECK=0
    -DTCC_TARGET_X86_64=1 -DTCC_TARGET_ORIONOS=1 -DONE_SOURCE=0
    '-DCONFIG_TCCDIR="/usr/lib/tcc"'
    '-DCONFIG_TCC_SYSINCLUDEPATHS="/usr/include:/usr/lib/tcc/include"'
    '-DCONFIG_TCC_LIBPATHS="/usr/lib/tcc"'
    '-DCONFIG_TCC_CRTPREFIX="/usr/lib/tcc"'
    '-DCONFIG_TRIPLET="x86_64-orionos"'
    '-DCONFIG_OS_RELEASE="OrionOS"'
    -I"$UPSTREAM_BUILD"
)
TARGET_SOURCES=(tcc.c libtcc.c tccpp.c tccgen.c tccdbg.c tccelf.c tccasm.c x86_64-gen.c x86_64-link.c i386-asm.c)
for source in "${TARGET_SOURCES[@]}"; do
    "$TARGET_CC" "${TARGET_FLAGS[@]}" -c "$UPSTREAM_BUILD/$source" -o "$OBJECT_DIR/${source%.c}.o"
done
"$TARGET_CC" -std=gnu11 -Os -ffreestanding -fno-pie -fno-pic -fno-stack-protector -fno-builtin -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -ffunction-sections -fdata-sections -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -c "$SCRIPT_DIR/port/runtime.c" -o "$OBJECT_DIR/runtime.o"
"$TARGET_CC" -std=gnu11 -Os -ffreestanding -fno-pie -fno-pic -fno-stack-protector -fno-builtin -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -ffunction-sections -fdata-sections -c "$SCRIPT_DIR/port/float_format.c" -o "$OBJECT_DIR/float_format.o"
"$TARGET_CC" -std=gnu11 -Os -ffreestanding -fno-pie -fno-pic -fno-stack-protector -fno-builtin -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -ffunction-sections -fdata-sections -I"$OS_DIR/user/libc/include" -c "$SCRIPT_DIR/port/allocator.c" -o "$OBJECT_DIR/allocator.o"
"$TARGET_CC" -c "$SCRIPT_DIR/port/setjmp.S" -o "$OBJECT_DIR/setjmp.o"

PACKAGE_ROOT="$TARGET_DIR/package"
mkdir -p "$PACKAGE_ROOT/bin" "$PACKAGE_ROOT/usr/include" "$PACKAGE_ROOT/usr/lib/tcc/include" "$PACKAGE_ROOT/usr/share/licenses/tinycc"
cp "$OS_DIR/build/user/start.o" "$TARGET_DIR/lib/crt1.o"
: > "$TARGET_DIR/obj/empty.c"
"$TARGET_CC" -ffreestanding -fno-pie -fno-pic -c "$TARGET_DIR/obj/empty.c" -o "$TARGET_DIR/lib/crti.o"
cp "$TARGET_DIR/lib/crti.o" "$TARGET_DIR/lib/crtn.o"
"$HOST_AR" rcs "$TARGET_DIR/lib/libc.a" \
    "$OS_DIR/build/user/libc.o" \
    "$OS_DIR/build/user/mman.o" \
    "$OS_DIR/build/user/resolver.o" \
    "$OBJECT_DIR/allocator.o" \
    "$OBJECT_DIR/runtime.o" \
    "$OBJECT_DIR/float_format.o" \
    "$OBJECT_DIR/setjmp.o"

"$TARGET_LD" -nostdlib -static -z max-page-size=0x1000 --gc-sections -T "$OS_DIR/user/user.ld" -o "$PACKAGE_ROOT/bin/tcc" \
    "$OS_DIR/build/user/start.o" \
    "$OBJECT_DIR/tcc.o" \
    "$OBJECT_DIR/libtcc.o" \
    "$OBJECT_DIR/tccpp.o" \
    "$OBJECT_DIR/tccgen.o" \
    "$OBJECT_DIR/tccdbg.o" \
    "$OBJECT_DIR/tccelf.o" \
    "$OBJECT_DIR/tccasm.o" \
    "$OBJECT_DIR/x86_64-gen.o" \
    "$OBJECT_DIR/x86_64-link.o" \
    "$OBJECT_DIR/i386-asm.o" \
    "$OBJECT_DIR/runtime.o" \
    "$OBJECT_DIR/float_format.o" \
    "$OBJECT_DIR/allocator.o" \
    "$OBJECT_DIR/setjmp.o" \
    "$OS_DIR/build/user/libc.o" \
    "$OS_DIR/build/user/mman.o" \
"$OS_DIR/build/user/resolver.o" \
"$TARGET_DIR/lib/libtcc1.a"

cp "$TARGET_DIR/lib/libtcc1.a" "$PACKAGE_ROOT/usr/lib/tcc/libtcc1.a"
cp "$TARGET_DIR/lib/libc.a" "$PACKAGE_ROOT/usr/lib/tcc/libc.a"
cp "$TARGET_DIR/lib/crt1.o" "$PACKAGE_ROOT/usr/lib/tcc/crt1.o"
cp "$TARGET_DIR/lib/crti.o" "$PACKAGE_ROOT/usr/lib/tcc/crti.o"
cp "$TARGET_DIR/lib/crtn.o" "$PACKAGE_ROOT/usr/lib/tcc/crtn.o"
cp -a "$SOURCE_DIR/include/." "$PACKAGE_ROOT/usr/lib/tcc/include/"
cp -a "$OS_DIR/user/libc/include/." "$PACKAGE_ROOT/usr/include/"
cp -a "$SCRIPT_DIR/port/include/." "$PACKAGE_ROOT/usr/include/"
cp "$SCRIPT_DIR/LICENSES/"* "$PACKAGE_ROOT/usr/share/licenses/tinycc/"
cp "$SOURCE_DIR/COPYING" "$SOURCE_DIR/RELICENSING" "$SCRIPT_DIR/UPSTREAM" "$PACKAGE_ROOT/usr/share/licenses/tinycc/"
find "$PACKAGE_ROOT" -type d -exec chmod 0755 {} +
find "$PACKAGE_ROOT" -type f -exec chmod 0644 {} +
chmod 0755 "$PACKAGE_ROOT/bin/tcc"

if ! readelf -h "$PACKAGE_ROOT/bin/tcc" | grep -q 'Type:.*EXEC'; then
    printf 'TinyCC executable is not a static ET_EXEC file\n' >&2
    exit 1
fi
if ! readelf -h "$PACKAGE_ROOT/bin/tcc" | grep -q 'Machine:.*X86-64'; then
    printf 'TinyCC executable is not an x86_64 ELF file\n' >&2
    exit 1
fi
if readelf -l "$PACKAGE_ROOT/bin/tcc" | grep -Eq 'INTERP|DYNAMIC'; then
    printf 'TinyCC executable unexpectedly requires a dynamic loader\n' >&2
    exit 1
fi
if [[ -n "$(nm -u "$PACKAGE_ROOT/bin/tcc")" ]]; then
    printf 'TinyCC executable has unresolved symbols\n' >&2
    exit 1
fi

printf 'Built host TinyCC compiler: %s\n' "$HOST_TCC"
printf 'Built OrionOS-native TinyCC executable: %s\n' "$PACKAGE_ROOT/bin/tcc"
printf 'Built OrionOS static runtime: %s\n' "$PACKAGE_ROOT/usr/lib/tcc/libtcc1.a"
printf 'Built OrionOS C library archive: %s\n' "$PACKAGE_ROOT/usr/lib/tcc/libc.a"
printf 'Native executable size: %s bytes\n' "$(stat -c '%s' "$PACKAGE_ROOT/bin/tcc")"
printf 'Native package payload size: %s bytes\n' "$(du -sb "$PACKAGE_ROOT" | awk '{print $1}')"
