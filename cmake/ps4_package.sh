#!/bin/sh
# ps4_package.sh <build folder> [<game files>]: puts eboot.bin and the PC
# version's files (gamedata.dat, gameaudio.dat, locdb.txt, buttonmap.cfg,
# resources/) into a package for the PS4. Without the game's files the
# package has none, and they go to /data/SuperMeatBoy/ on the console.
# Pictures and music for the home screen come from package/ps4; see the
# README.md there.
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

# What the player put into package/ps4, whatever the case of its name.
art=$(cd "$(dirname "$0")/../package/ps4" && pwd)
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
mkdir -p "$build/package/sce_sys/about" "$build/package/sce_module"
cd "$build/package"
cp ../eboot.bin .
cp "$sample"/sce_module/*.prx sce_module/
cp "$sample/sce_sys/about/right.sprx" sce_sys/about/
cp "$sample/sce_sys/icon0.png" sce_sys/icon0.png
add sce_sys/icon0.png 512 512
add sce_sys/pic0.png 1920 1080
add sce_sys/pic1.png 1920 1080
add sce_sys/snd0.at9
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
sfo TITLE Utf8 128 "Super Meat Boy: ReGrinded!"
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
