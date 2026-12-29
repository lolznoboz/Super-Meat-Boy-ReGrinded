#!/bin/sh
# ps3_package.sh <build folder> [<game files>]: puts EBOOT.BIN and the PC
# version's files (gamedata.dat, gameaudio.dat, locdb.txt, buttonmap.cfg,
# resources/) into a package for the PS3. Without the game's files the
# package has none, and they go to /dev_hdd0/game/<id>/USRDIR/ over FTP.
# Pictures and music for the XMB come from package/ps3; see the README.md
# there.
set -e
build=$1
game=$2
id=$3
bin=$PS3DEV/bin
content=UP0001-${id}_00-SUPERMEATBOYPORT

# What the player put into package/ps3, whatever the case of its name.
art=$(cd "$(dirname "$0")/../package/ps3" && pwd)
own() { find "$art" -maxdepth 1 -type f -iname "$1" | head -n 1; }
# picture <file> <width> <height>: says so if it isn't what the console wants.
picture() {
    set -- "$1" "$2" "$3" $(od -An -tu1 -N24 "$1")
    if [ "$5 $6 $7" != "80 78 71" ]; then echo "$1 is not a PNG" >&2; exit 1; fi
    width=$(((${20} << 24) + (${21} << 16) + (${22} << 8) + ${23}))
    height=$(((${24} << 24) + (${25} << 16) + (${26} << 8) + ${27}))
    if [ "$width $height" != "$2 $3" ]; then
        echo "warning: $1 is $width x $height, it should be $2 x $3" >&2
    fi
}
# add <name in the package> [<width> <height>]
add() {
    file=$(own "$(basename "$1")")
    if [ -z "$file" ]; then return 0; fi
    if [ -n "$2" ]; then picture "$file" "$2" "$3"; fi
    cp "$file" "$1"
    echo "Added $file"
}

rm -rf "$build/package"
mkdir -p "$build/package/USRDIR"
cd "$build/package"
cp "$bin/ICON0.PNG" ICON0.PNG
add ICON0.PNG 320 176
add PIC0.PNG 1000 560
add PIC1.PNG 1920 1080
add SND0.AT3
"$bin/make_self_npdrm" ../SuperMeatBoy.stripped.elf USRDIR/EBOOT.BIN $content > /dev/null
"$bin/sfo" --title "Super Meat Boy" --appid $id -f "$bin/sfo.xml" PARAM.SFO
add PARAM.SFO
if ! grep -aq "$id" PARAM.SFO; then
    echo "The title id in $(own PARAM.SFO) is not $id" >&2
    exit 1
fi
if [ -n "$game" ]; then
    for file in gamedata.dat gameaudio.dat locdb.txt buttonmap.cfg; do
        cp "$game/$file" USRDIR/
    done
    # Made by the player or a mod; not everyone has it.
    if [ -f "$game/new_gamedata.dat" ]; then cp "$game/new_gamedata.dat" USRDIR/; fi
    for file in textures.dat ps3textures.dat; do
        if [ -f "$game/$file" ]; then cp "$game/$file" USRDIR/; break; fi
    done
    cp -r "$game/resources" USRDIR/
fi
"$bin/pkg" --contentid $content ./ ../SuperMeatBoy.pkg > /dev/null
"$bin/package_finalize" ../SuperMeatBoy.pkg
echo "Made $build/SuperMeatBoy.pkg"
