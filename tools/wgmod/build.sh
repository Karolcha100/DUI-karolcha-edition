#!/bin/sh
# Builds version.dll (32-bit Windows) with clang + lld; no Windows SDK or mingw needed.
set -e
cd "$(dirname "$0")"
LLVM=${LLVM:-/usr/lib/llvm/20/bin}
mkdir -p build
"$LLVM/llvm-dlltool" -m i386 -k -d src/kernel32.def -l build/kernel32.lib
clang -target i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -msse2 -mfpmath=sse -fno-vectorize -fno-slp-vectorize \
      -fno-asynchronous-unwind-tables -Wall -Wextra -Wno-unused-parameter -c src/wgmod.c -o build/wgmod.obj
"$LLVM/lld-link" /dll /nologo /machine:x86 /nodefaultlib /entry:DllMain /subsystem:windows \
      /def:src/version.def /out:build/version.dll /map:build/version.map build/wgmod.obj build/kernel32.lib
echo "built $(pwd)/build/version.dll"
