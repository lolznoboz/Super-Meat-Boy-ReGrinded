# Your own pictures for the PS3 package

Put any of these files into this folder and make the package again
(`ninja -C build-ps3 package`, see `docs/PORTING.md`). All are optional.

| File | What it is | Size |
|---|---|---|
| `ICON0.PNG` | the game's icon in the XMB | 320 x 176 |
| `PIC0.PNG` | the picture over the background, on wide screens | 1000 x 560 |
| `PIC1.PNG` | the background in the XMB | 1920 x 1080 |
| `SND0.AT3` | the music in the XMB (ATRAC3) | |
| `PARAM.SFO` | the title and the other settings | |

Without an `ICON0.PNG` the package gets the one of PSL1GHT. Without a
`PARAM.SFO` one is made, with the title from `cmake/ps3_package.sh`. The title id
in yours has to be the package's, `SMBP00002` (`SMB_PS3_ID` in
`cmake/Ports.cmake`).

Git ignores what you put here. Only share pictures and music you may share.
