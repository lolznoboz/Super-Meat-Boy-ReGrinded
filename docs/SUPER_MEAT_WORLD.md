# Super Meat World

The PC game's user-made levels. They come from Team Meat's own site, not
from Steam. The site still answered on 2026-12-23.

## Requests

`POST http://team-meat.com/getLevel.php`, `User-Agent: Tommunism`, a form
body with `auth=TOKEN` last. Plain HTTP, as in the original.

* `action=auth` gives `<auth><id value="TOKEN"/></auth>`. The token is kept
  and renewed once when an answer is `<status><success value="false"/></status>`.
* Fields are `<name value="..."/>`. Level, chapter and author names are
  base64, and so is `<level_data>`, a whole `.smbl` file.

| action | used for |
|---|---|
| `fetchapters`, `fetlevels` | the Featured page |
| `recchapters`, `chapterlist`, `levellist` | the lists: recommended, chapters, levels |
| `chaptersearch`, `levelsearch` | the search box |
| `chapterlevels`, `chapter`, `level` | what is needed to play |
| `unknown` | Enter the Unknown: 20 levels of a difficulty |
| `levelstats` | **writes**: deaths and rating of a finished level |
| `upload`, `uploadchapter` | **write**: the level editor's, not rebuilt |

## Differences from the original

* `levelstats` is only sent when the game is started with `-smwstats`. The
  original always sends it, and it changes a public site's data. Rating a
  level works on screen either way.
* When the site does not answer, the lists stay empty; the original's wheel
  turns for ever.
* Downloaded levels are checked (`Portal_CheckLevel`) before they are
  loaded, since anyone could upload one and plain HTTP can be altered.
* A gamepad works the browser. In the original it can only go back. The
  stick or d-pad picks a button of the page (up from the top wraps to the
  bottom; left and right on a line of a list turn the page), A clicks it, B goes back and the bumpers change tabs. The X / O
  setting applies. A on the search box lets the keyboard type; A again
  searches and B stops typing. Moving the mouse takes over again.
* Not rebuilt: uploading and the race mode's `racechapter`.

As in the original: the "Tile Set", number and character headings and the
web button do nothing, and best times are not kept.

## Achievements

`ACH_KID_GIFT_1` is any level of "the kids xmas" (chapter 562, levels 5565
to 5569), `ACH_KID_GIFT_2` all five in one run of the game.
