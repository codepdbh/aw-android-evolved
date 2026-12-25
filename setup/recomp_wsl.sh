#!/usr/bin/env bash
# Recompiles Advanced Warfare's executables on WSL without root, from the two
# disc executables in aw/tu0/, and copies the trees back to this checkout.
#   wsl -- bash setup/recomp_wsl.sh "aw awmp"
# The work happens in ~/aw-evolved on the Linux file system, which is many times
# faster than /mnt/<drive>. LLVM 18 is unpacked there too: nothing is installed.
set -euo pipefail
CHECKOUT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
TITLES=${1:-aw awmp}
WORK=${WORK:-$HOME/aw-evolved}
LLVM=$WORK/llvm18
mkdir -p "$WORK/src/out/logs" "$WORK/dl"
if [ ! -x "$LLVM/bin/clang++" ]; then
    file=clang+llvm-18.1.8-x86_64-linux-gnu-ubuntu-18.04.tar.xz
    curl -fsSL --retry 3 -o "$WORK/dl/$file" \
        "https://github.com/llvm/llvm-project/releases/download/llvmorg-18.1.8/$file"
    # LLVM_SHA256=<hash> checks the download; the hash is printed either way.
    got=$(sha256sum < "$WORK/dl/$file" | cut -d' ' -f1); echo "LLVM archive sha256 $got"
    if [ -n "${LLVM_SHA256:-}" ] && [ "$got" != "$LLVM_SHA256" ]; then echo "LLVM: wrong SHA-256" >&2; exit 1; fi
    mkdir -p "$LLVM.part"
    tar -xf "$WORK/dl/$file" -C "$LLVM.part" --strip-components=1 --wildcards \
        '*/bin/clang*' '*/bin/llvm-ar' '*/bin/llvm-ranlib' '*/lib/clang/*'
    mv "$LLVM.part" "$LLVM"; rm -f "$WORK/dl/$file"
fi
# That LLVM wants libtinfo.so.5, which Ubuntu 24.04 no longer has: the library
# alone is taken from Ubuntu 22.04's package, checked against its package list.
export LD_LIBRARY_PATH="$LLVM/lib"
if ! "$LLVM/bin/clang" --version > /dev/null 2>&1; then
    mirror=https://mirrors.edge.kernel.org/ubuntu
    entry=$(curl -fsSL --retry 3 "$mirror/dists/jammy-updates/universe/binary-amd64/Packages.gz" | gzip -dc |
        awk -v RS= '/^Package: libtinfo5\n/' | awk '/^Filename:/{f=$2} /^SHA256:/{h=$2} END{print f, h}')
    read -r deb hash <<< "$entry"
    [ -n "$hash" ] || { echo "libtinfo5 is not in Ubuntu's package list" >&2; exit 1; }
    curl -fsSL --retry 3 -o "$WORK/dl/libtinfo5.deb" "$mirror/$deb"
    echo "$hash  $WORK/dl/libtinfo5.deb" | sha256sum -c -
    rm -rf "$WORK/dl/tinfo"; dpkg-deb -x "$WORK/dl/libtinfo5.deb" "$WORK/dl/tinfo"
    mkdir -p "$LLVM/lib"; find "$WORK/dl/tinfo" -name 'libtinfo.so.5*' -exec cp -a {} "$LLVM/lib/" \;
    "$LLVM/bin/clang" --version
fi
SRC=$WORK/src
for part in config patches tools switch runtime cmake setup build.sh aw/tu0; do
    mkdir -p "$SRC/$(dirname "$part")"
    if [ -d "$CHECKOUT/$part" ]; then mkdir -p "$SRC/$part"; cp -r "$CHECKOUT/$part/." "$SRC/$part/"; else cp "$CHECKOUT/$part" "$SRC/$part"; fi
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
    rm -rf "$CHECKOUT/$PPC"; cp -r "$PPC" "$CHECKOUT/$PPC"; cp "config/$TABLES" "$CHECKOUT/config/"
done
if [ ! -d "$CHECKOUT/XenonRecomp" ]; then
    mkdir -p "$CHECKOUT/XenonRecomp"
    tar -C "$XENON" --exclude=.git --exclude=build -cf - . | tar -C "$CHECKOUT/XenonRecomp" -xf -
fi
step "done"
