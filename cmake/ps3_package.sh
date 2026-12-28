#!/bin/sh
# ps3_package.sh <build folder> [<game files>]: puts EBOOT.BIN and the PC
# version's files (gamedata.dat, gameaudio.dat, locdb.txt, buttonmap.cfg,
# resources/) into a package for the PS3. Without the game's files the
# package has none, and they go to /dev_hdd0/game/<id>/USRDIR/ over FTP.
#   SMB_PS3_ICON   a 320x176 PNG for the icon (else the toolkit's)
set -e
build=$1
game=$2
id=$3
bin=$PS3DEV/bin
content=UP0001-${id}_00-SUPERMEATBOYPORT

rm -rf "$build/package"
mkdir -p "$build/package/USRDIR"
cd "$build/package"
cp "${SMB_PS3_ICON:-$bin/ICON0.PNG}" ICON0.PNG
"$bin/make_self_npdrm" ../SuperMeatBoy.stripped.elf USRDIR/EBOOT.BIN $content > /dev/null
"$bin/sfo" --title "Super Meat Boy" --appid $id -f "$bin/sfo.xml" PARAM.SFO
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
