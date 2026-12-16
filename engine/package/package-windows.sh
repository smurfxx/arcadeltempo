#!/bin/sh
# Builds the Windows package: dist/ArkOfTime-windows-x86_64.zip with aotplay.exe, SDL2.dll, the
# instructions and the licence. Runs in an MSYS2 MINGW64 shell with these packages:
#   pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-SDL2 zip
#
#   sh engine/package/package-windows.sh
#
# Run it from the root of the repository. The GitHub workflow does the same on windows-latest.
set -eu

root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"

build="build-windows"
cmake -S engine -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --target aotplay

name="ArkOfTime"
stage="dist/windows/$name"
rm -rf "dist/windows"
mkdir -p "$stage/gioco"
cp "$build/aotplay.exe" "$stage/"
strip "$stage/aotplay.exe" 2>/dev/null || true
# SDL2.dll and whatever it needs from MSYS2 (Windows' own DLLs are on every PC)
for dll in $(ldd "$stage/aotplay.exe" | awk '$3 ~ /^\/mingw64\// {print $3}'); do
    cp "$dll" "$stage/"
    for dep in $(ldd "$dll" | awk '$3 ~ /^\/mingw64\// {print $3}'); do cp "$dep" "$stage/"; done
done
ls "$stage"/*.dll
# text files with Windows line ends, so that Notepad of old Windows versions shows them right
for f in LEGGIMI.txt README.txt; do sed 's/$/\r/' "engine/package/$f" > "$stage/$f"; done
sed 's/$/\r/' LICENSE > "$stage/LICENSE.txt"
cp cdimage.py "$stage/"
# for RecompLauncher: next to the program, in every package
cp recomplauncher.json "$stage/"

rm -f "dist/$name-windows-x86_64.zip"
(cd dist/windows && zip -r -q "../$name-windows-x86_64.zip" "$name")
echo "Pronto: dist/$name-windows-x86_64.zip"
