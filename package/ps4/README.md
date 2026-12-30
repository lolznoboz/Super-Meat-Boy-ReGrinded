# Your own pictures for the PS4 package

Put any of these files into this folder and make the package again
(`ninja -C build-ps4 package`, see `docs/PORTING.md`). All are optional.

| File | What it is | Size |
|---|---|---|
| `icon0.png` | the game's icon on the home screen | 512 x 512 |
| `pic0.png` | the picture while the game starts | 1920 x 1080 |
| `pic1.png` | the background on the home screen | 1920 x 1080 |
| `snd0.at9` | the music on the home screen (ATRAC9) | |

Save the pictures as PNG without transparency. Without an `icon0.png` the
package gets the one of the OpenOrbis toolchain.

The title and the rest of `param.sfo` are the lines that start with `sfo` in
`cmake/ps4_package.sh`. Leave `ATTRIBUTE` as it is: it gives the game
all of a PS4 Pro, which `2160p.txt` needs (see `docs/PORTING.md`).

Git ignores what you put here. Only share pictures and music you may share.
