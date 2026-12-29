# Teh Internets

The Xbox 360 game's online world: chapters of 20 levels that Team Meat put on
Xbox LIVE after the release. The PC game has Super Meat World in its place
(both are chapter 9). It kept the art (`iworldmenu.am`, `internetsmenu.am`,
`iloading.am`, `internetsintro.am`), the texts and the chapter list's code
(`SMBInternetChapterSel`, 0x004bc2e0 to 0x004bcd10), but nothing opens the
list and its download does nothing. A completely offline solution has been implemented.
Preserving the levels in a playable state for as long as it can.

## Files

The chapters go in `Levels/TehInternets` (or `Levels/TehInternets/TehInternets`)
next to the game, or in the same folder inside `new_gamedata.dat` or a mod's
archive; a loose chapter wins over a packed one of the same name. Each is two files:

* `Butcher_Boy.chapter`: text, like the game's own `Levels/*.chapter`. The
  list shows the file's name with spaces for `_`; the level select shows
  `name`. `overridechar` is a 360 character type + 1 (24 is Gish), or empty.
* `Butcher_Boy.chapter.dat`: its `.smbl` files, an archive like
  `gamedata.dat`, with names that have no folder.

The levels' `id` is their record in the save. The eight chapters use 350 to
579, which no level of the game's own chapters uses; any id outside 350 to 589
gets no record.

## In the game

* It opens at 20 bandages, with the "You Unlocked" message, as on the 360
  (0x82160270).
* World map: left from the Forest, before Super Meat World. Select opens the
  list, then the chapter's intro and level select, because I genuinely don't know
  how to put both of them on the world selector without it looking awkward.
* Settings, World Settings, Worlds: Both, Super Meat World or Teh Internets
  (`onlineworlds` in `Reg0.dat`: 0, 1, 2). With Both, Teh Internets is only on
  the map when there are chapters. With only Teh Internets
  picked and too few bandages, the map has neither.

## Differences from the 360

* No server, so no loading wheel or connection messages. They're completely offline!
Though I will miss that funny little animation of Dr Fetus using the computer
* The list's last column has the levels beaten, not the date the chapter was
  put online.
* Levels keep the best time, the A+ and the bandage. They do not count for
  the game's percentage, bandages, unlocks or achievements.
* No leaderboards for its levels.
