#!/bin/sh
# ps4_package.sh <build folder> [<game files>]: puts eboot.bin and the PC
# version's files (gamedata.dat, gameaudio.dat, locdb.txt, buttonmap.cfg,
# resources/) into a package for the PS4. Without the game's files the
# package has none, and they go to /data/SuperMeatBoy/ on the console.
#   SMB_PS4_ICON   a 512x512 PNG for the icon (else the toolchain's)
#   SMB_PKGTOOL    another PkgTool.Core for the last step. The Linux one
#                  wants OpenSSL 1.1; under WSL the toolchain's Windows one
#                  (bin/windows/PkgTool.Core.exe) does it too, with
#                  DOTNET_ROLL_FORWARD=Major and WSLENV=DOTNET_ROLL_FORWARD
set -e
build=$1
game=$2
bin=$OO_PS4_TOOLCHAIN/bin/linux
sample=$OO_PS4_TOOLCHAIN/samples/hello_world
id=SMBP00001
content=IV0000-${id}_00-SUPERMEATBOYPORT
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1

rm -rf "$build/package"
mkdir -p "$build/package/sce_sys/about" "$build/package/sce_module"
cd "$build/package"
cp ../eboot.bin .
cp "$sample"/sce_module/*.prx sce_module/
cp "$sample/sce_sys/about/right.sprx" sce_sys/about/
cp "${SMB_PS4_ICON:-$sample/sce_sys/icon0.png}" sce_sys/icon0.png
if [ -n "$game" ]; then
    for file in gamedata.dat gameaudio.dat locdb.txt buttonmap.cfg; do
        cp "$game/$file" .
    done
    # Made by the player or a mod; not everyone has it.
    if [ -f "$game/new_gamedata.dat" ]; then cp "$game/new_gamedata.dat" .; fi
    for file in textures.dat ps3textures.dat; do
        if [ -f "$game/$file" ]; then cp "$game/$file" .; break; fi
    done
    cp -r "$game/resources" .
fi

sfo() { "$bin/PkgTool.Core" sfo_setentry sce_sys/param.sfo "$1" --type "$2" --maxsize "$3" --value "$4"; }
"$bin/PkgTool.Core" sfo_new sce_sys/param.sfo
sfo APP_TYPE Integer 4 1
sfo APP_VER Utf8 8 01.00
# The game knows of the PS4 Pro (which else gives it no more than a PS4 has).
sfo ATTRIBUTE Integer 4 8388608
sfo CATEGORY Utf8 4 gde
sfo CONTENT_ID Utf8 48 $content
sfo DOWNLOAD_DATA_SIZE Integer 4 0
sfo FORMAT Utf8 4 obs
sfo SYSTEM_VER Integer 4 1020
sfo TITLE Utf8 128 "Super Meat Boy"
sfo TITLE_ID Utf8 12 $id
sfo VERSION Utf8 8 01.00

files=$(find . -type f ! -name '*.gp4' | sed 's|^\./||' | sort | tr '\n' ' ')
"$bin/create-gp4" -out pkg.gp4 --content-id=$content --files "$files"
# create-gp4 only knows the folders of its samples.
folders=
if [ -n "$game" ]; then
    folders='<dir targ_name="resources">'
    for folder in resources/*/; do
        folders="$folders<dir targ_name=\"$(basename "$folder")\" />"
    done
    folders="$folders</dir>"
fi
awk -v folders="$folders" '
    /<dir targ_name="assets">/ { skip = 1; print folders }
    !skip { print }
    skip && /^\t\t<\/dir>/ { skip = 0 }' pkg.gp4 > pkg2.gp4
mv pkg2.gp4 pkg.gp4
"${SMB_PKGTOOL:-$bin/PkgTool.Core}" pkg_build pkg.gp4 ..
echo "Made $build/$content.pkg"
