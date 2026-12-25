#!/usr/bin/env bash
# Recompiles Advanced Warfare's executables on WSL without root, from the two
# disc executables in aw/tu0/, and copies the trees back to this checkout.
#   wsl -- bash setup/recomp_wsl.sh "aw awmp"
# The work happens in ~/aw-evolved on the Linux file system, which is many times
# faster than /mnt/<drive>. LLVM 18 is unpacked there too: nothing is installed.
set -euo pipefail
REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
TITLES=${1:-aw awmp}
WORK=${WORK:-$HOME/aw-evolved}
LLVM=$WORK/llvm18
mkdir -p "$WORK/src/out/logs" "$WORK/dl"
if [ ! -x "$LLVM/bin/clang++" ]; then
    file=clang+llvm-18.1.8-x86_64-linux-gnu-ubuntu-18.04.tar.xz
    curl -fL --retry 3 -o "$WORK/dl/$file" \
        "https://github.com/llvm/llvm-project/releases/download/llvmorg-18.1.8/$file"
    # LLVM_SHA256=<hash> checks the download; the hash is printed either way.
    got=$(sha256sum < "$WORK/dl/$file" | cut -d' ' -f1); echo "LLVM archive sha256 $got"
    if [ -n "${LLVM_SHA256:-}" ] && [ "$got" != "$LLVM_SHA256" ]; then echo "LLVM: wrong SHA-256" >&2; exit 1; fi
    mkdir -p "$LLVM.part"
    tar -xf "$WORK/dl/$file" -C "$LLVM.part" --strip-components=1 --wildcards \
        '*/bin/clang*' '*/bin/llvm-ar' '*/bin/llvm-ranlib' '*/lib/clang/*'
    mv "$LLVM.part" "$LLVM"; rm -f "$WORK/dl/$file"
fi
SRC=$WORK/src
for part in config patches tools switch runtime cmake setup build.sh aw/tu0; do
    mkdir -p "$SRC/$(dirname "$part")"
    if [ -d "$REPO/$part" ]; then mkdir -p "$SRC/$part"; cp -r "$REPO/$part/." "$SRC/$part/"; else cp "$REPO/$part" "$SRC/$part"; fi
done
cd "$SRC"
find patches switch tools build.sh -type f \( -name '*.sh' -o -name '*.patch' -o -name '*.py' \) -exec sed -i 's/\r$//' {} +
export PATH="$LLVM/bin:$PATH" CLANG=clang++
source switch/build_recompiler.sh
build_recompiler
recompiled_with() {
    abi() { tr -d '\r' < "$1" | sha256sum | cut -d' ' -f1; }
    printf 'recompiler %s\nrecompiler-patch %s\nconfiguration %s\nshared-header %s\n' "$XENON_COMMIT" \
        "$(abi patches/xenonrecomp-mw2.patch)" "$(abi "config/$1")" "$(abi tools/genshared.py)"
}
for t in $TITLES; do
    case "$t" in
        aw)   XEX=default;    PPC=ppc_aw;    TOML=AW.toml;   TABLES=aw_switch_tables.toml;   WANT="207 210 415" ;;
        awmp) XEX=default_mp; PPC=ppc_aw_mp; TOML=AWMP.toml; TABLES=awmp_switch_tables.toml; WANT="204 230 415" ;;
        *) echo "unknown title $t" >&2; exit 1 ;;
    esac
    python3 tools/check_aw_xex.py aw/tu0/$XEX.xex
    export MW2_TITLE=$t MW2_VERSION=tu0
    step "recompile $XEX.xex"
    python3 tools/xexdump.py aw/tu0/$XEX.xex aw/tu0/$XEX.pe > "$LOGS/${t}_xexdump.log" 2>&1
    "$ANALYSE_EXE" aw/tu0/$XEX.xex config/$TABLES > "$LOGS/${t}_analyse.log" 2>&1
    python3 tools/intext_switch_tables.py > "$LOGS/${t}_intext.log" 2>&1
    rm -rf "$PPC"; mkdir "$PPC"
    (cd config && "$XENON_EXE" "$TOML" ../XenonRecomp/XenonUtils/ppc_context.h) > "$LOGS/${t}_recomp.log" 2>&1
    echo "files $(ls "$PPC" | wc -l), tables $(grep -cF '[[switch]]' config/$TABLES), errors $(grep -cE 'Unrecognized instruction|trying to jump outside function' "$LOGS/${t}_recomp.log") (tested disc: $WANT)"
    python3 tools/genshared.py > "$LOGS/${t}_genshared.log" 2>&1
    recompiled_with "$TOML" > "$PPC/recompiled_with.txt"
    python3 tools/gen_kernel_stubs.py > "$LOGS/${t}_stubs.log" 2>&1
    rm -rf "$REPO/$PPC"; cp -r "$PPC" "$REPO/$PPC"; cp "config/$TABLES" "$REPO/config/"
done
if [ ! -d "$REPO/XenonRecomp" ]; then
    mkdir -p "$REPO/XenonRecomp"
    tar -C "$XENON" --exclude=.git --exclude=build -cf - . | tar -C "$REPO/XenonRecomp" -xf -
fi
step "done"
