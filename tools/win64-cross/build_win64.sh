#!/usr/bin/env bash
# Cross-builds hmp3.exe for 64-bit Windows (7 or later, tested target: 11) on Linux
# with clang + lld, the mingw-w64 v13.0.0 headers and the small runtime in this
# folder (crt0.c, chkstk.S, import libraries for msvcrt.dll and kernel32.dll).
#
#   build_win64.sh HMP3_SOURCE_DIR OUTPUT.exe [MINGW_HEADERS_SYSROOT]
#
# The sysroot needs <sysroot>/x86_64-w64-mingw32/include with mingw-w64's
# mingw-w64-headers/crt/* and mingw-w64-headers/include/* copied in, plus
# _mingw.h made from _mingw.h.in with @DEFAULT_MSVCRT_VERSION@ = 0x700 and
# @DEFAULT_WIN32_WINNT@ = 0x601 (no configure run needed). A normal MinGW-w64
# toolchain (MSYS2 "mingw64") can instead build the tree with its Makefile.
set -euo pipefail
SRC=$(cd "$1" && pwd)/hmp3/src
OUT=$2
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SYSROOT=${3:-$HERE/sysroot}
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

T="--target=x86_64-w64-mingw32 --sysroot=$SYSROOT"
CFL="$T -O2 -march=x86-64 -I$SRC/pub -DIEEE_FLOAT -D_FILE_OFFSET_BITS=64 -D__USE_MINGW_ANSI_STDIO=0 -w"

# runtime
mkdir -p "$WORK/rt" "$WORK/enc"
clang $T -O2 -fno-builtin -fno-math-errno -D__USE_MINGW_ANSI_STDIO=0 -w -c "$HERE/crt0.c" -o "$WORK/rt/crt0.o"
clang $T -c "$HERE/chkstk.S" -o "$WORK/rt/chkstk.o"
llvm-dlltool -m i386:x86-64 -d "$HERE/msvcrt.def" -l "$WORK/rt/libmsvcrt.a"
llvm-dlltool -m i386:x86-64 -d "$HERE/kernel32.def" -l "$WORK/rt/libkernel32.a"

# encoder
for f in "$SRC"/*.c; do
  clang $CFL -c "$f" -o "$WORK/enc/$(basename "$f" .c).o"
done
for f in "$SRC"/*.cpp "$SRC"/test/tomp3.cpp; do
  clang $CFL -x c++ -fno-exceptions -fno-rtti -fno-asynchronous-unwind-tables \
    -c "$f" -o "$WORK/enc/$(basename "$f" .cpp).o"
done

clang $T -fuse-ld=lld -nostdlib -o "$OUT" \
  "$WORK"/enc/*.o "$WORK"/rt/crt0.o "$WORK"/rt/chkstk.o \
  -L"$WORK/rt" -lmsvcrt -lkernel32 \
  -Wl,--subsystem,console:6.1 -Wl,-e,mainCRTStartup -Wl,--dynamicbase -Wl,--nxcompat \
  -Wl,--high-entropy-va -Wl,--stack,8388608 -s
echo "built $OUT"
