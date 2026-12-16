#!/bin/sh
# Builds the Linux / Steam Deck package: dist/ArkOfTime-linux-x86_64.tar.gz with aotplay, the
# launcher for Steam, the instructions, the licence and (in the Steam Runtime) SDL2.
#
#   sh engine/package/package-linux.sh            build with the compilers of this machine
#   sh engine/package/package-linux.sh --runtime  build inside the Steam Runtime 3 "sniper" SDK (Docker
#                                                 or Podman): old glibc, runs on any SteamOS and recent Linux
#
# Run it from the root of the repository. The GitHub workflow runs it inside the runtime.
set -eu

root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"

if [ "${1:-}" = "--runtime" ]; then
    engine=""
    for e in podman docker; do
        if command -v "$e" >/dev/null 2>&1; then engine="$e"; break; fi
    done
    [ -n "$engine" ] || { echo "Serve Docker o Podman per --runtime / --runtime needs Docker or Podman" >&2; exit 1; }
    image="registry.gitlab.steamos.cloud/steamrt/sniper/sdk:latest"
    exec "$engine" run --rm -u "$(id -u):$(id -g)" -v "$root:/src" -w /src "$image" \
        sh engine/package/package-linux.sh
fi

build="build-linux"
cmake -S engine -B "$build" -DCMAKE_BUILD_TYPE=Release -DAOT_PORTABLE=ON
cmake --build "$build" --target aotplay -j"$(nproc)"

name="ArkOfTime"
stage="dist/linux/$name"
rm -rf "dist/linux"
mkdir -p "$stage/lib" "$stage/gioco"
cp "$build/aotplay" "$stage/"
strip "$stage/aotplay" 2>/dev/null || true
cp engine/package/ArkOfTime.sh engine/package/LEGGIMI.txt engine/package/README.txt cdimage.py "$stage/"
# for RecompLauncher: next to the program, in every package
cp recomplauncher.json "$stage/"
cp LICENSE "$stage/LICENSE.txt"
chmod +x "$stage/aotplay" "$stage/ArkOfTime.sh"

# SDL2 goes in only from the Steam Runtime, whose SDL2 is built to run anywhere; a distribution's
# SDL2 needs that distribution's libraries (libdecor, libsamplerate, ... or SDL3 for sdl2-compat),
# so then the one of the system it runs on is better (SteamOS has it).
sdl="$(ldd "$build/aotplay" | awk '/libSDL2-2\.0\.so\.0/ {print $3}')"
if grep -qi steamrt /etc/os-release 2>/dev/null && [ -n "$sdl" ] && [ -f "$sdl" ]; then
    cp -L "$sdl" "$stage/lib/libSDL2-2.0.so.0"
    echo "SDL2 incluso: $sdl"
    # recent runtimes ship sdl2-compat, which loads SDL3 at run time: SDL3 goes in too
    if grep -q 'libSDL3\.so\.0' "$sdl"; then
        sdl3="$(ldconfig -p | awk '/libSDL3\.so\.0 .*x86-64/ {print $NF; exit}')"
        [ -n "$sdl3" ] || sdl3="$(dirname "$sdl")/libSDL3.so.0"
        [ -f "$sdl3" ] || { echo "sdl2-compat senza libSDL3.so.0: impossibile includerla" >&2; exit 1; }
        cp -L "$sdl3" "$stage/lib/libSDL3.so.0"
        echo "SDL3 incluso (per sdl2-compat): $sdl3"
    fi
else
    rmdir "$stage/lib"
    echo "SDL2 non incluso: si usa quella del sistema (SteamOS la ha)"
fi

# the newest glibc the binary asks for: SteamOS 3.5+ has 2.37 or later
need="$(objdump -T "$stage/aotplay" | grep -o 'GLIBC_[0-9.]*' | sort -t. -k2,2n -k3,3n -u | tail -n 1)"
echo "glibc richiesta: $need"
case "$need" in
    GLIBC_2.3[89]*|GLIBC_2.[4-9]*)
        echo "ATTENZIONE: $need è più recente di quella di alcune versioni di SteamOS; per un pacchetto sicuro usa --runtime" >&2 ;;
esac

tar -C dist/linux -czf "dist/$name-linux-x86_64.tar.gz" "$name"
echo "Pronto: dist/$name-linux-x86_64.tar.gz"
