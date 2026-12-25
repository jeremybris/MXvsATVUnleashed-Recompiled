#!/bin/sh
# ./release.sh VERSION, like ./release.sh v1.0.0. The version, system and processor are in the archive's name, by which
# launchers (RecompLauncher) pick the file. No game code goes in it: the first start builds that from the player's copy.
set -e
cd "$(dirname "$0")"
[ -n "$1" ] || { echo "Usage: ./release.sh VERSION, like ./release.sh v1.0.0"; exit 1; }
EXE=MXvsATV
NAME="MXvsATVUnleashed-Recompiled-$1-Linux-x64"
OUT=out/build/linux-release
[ -x "$OUT/$EXE" ] || ./build.sh
SDK=$(cat "$OUT/sdk_dir.txt")
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
DIR="$STAGE/$NAME"
mkdir -p "$DIR/assets" "$DIR/compiler"
cp "$OUT/$EXE" "$OUT/libdxcompiler.so" "$OUT/libdxil.so" recomplauncher.json README.md "$SDK/THIRD_PARTY.txt" "$DIR/"
# the compiler folder without its work folder
for part in xbe_recomp config include xdk; do cp -r "$OUT/compiler/$part" "$DIR/compiler/"; done
strip "$DIR/$EXE" "$DIR/compiler/xbe_recomp"
chmod 755 "$DIR/$EXE" "$DIR/compiler/xbe_recomp"
# nothing made from the game may be in the archive
if find "$DIR" -name "$EXE.so" -o -name '*.xbe' -o -name '*.iso' -o -name 'x86_recomp.[0-9]*' -o -name 'x86_func_mapping*' | grep .; then
    echo "Game files in the release folder."
    exit 1
fi
tar -C "$STAGE" --owner=0 --group=0 -cJf "$NAME.tar.xz" "$NAME"
echo "$NAME.tar.xz"
