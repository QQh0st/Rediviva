# Gamelist

Rediviva reads EmulationStation `gamelist.xml`. The same card can be scraped for EmulationStation on a Steam Deck, Android, or anywhere else. Rediviva does not write a gamelist and does not add its own tags.

Lookup is `gamelist.xml` in the ROM directory, then `miyoogamelist.xml`. If neither file is there, the search walks up to the system folder and stops at a directory named `roms`. An entry matches the path relative to the file that holds the list (`usa/Game.zip`). The file name is used only when no relative path matched, so two ROMs with the same name in different folders stay distinct.

Text fields decode XML character references (`&amp;` `&lt;` `&gt;` `&quot;` `&apos;` and numeric `&#NNN;` / `&#xHH;`) to UTF-8. CDATA is kept as written. Attributes on `<game>` (EmulationStation writes `id` and `source`) are ignored, and so is any tag that is not in the list below.

## Fields

| Tag | Use |
| --- | --- |
| `path` | Match the ROM. `./` is the folder that contains the gamelist. |
| `name` | Row title. The file name is used when this is missing. |
| `desc` | Info screen only. It is not kept on every game. |
| `image` | Box art. A missing file falls through to `thumbnail`. |
| `thumbnail` | Used when `image` is missing or the file is not on disk. |
| `rating` | Float from 0 to 1. Missing, empty, or unparsable draws no label. |
| `releasedate` | `YYYYMMDDTHHMMSS`. Shown on the info screen. |
| `developer` | Info screen. |
| `publisher` | Info screen. |
| `genre` | Info screen. |
| `players` | Info screen. |

`images/` and `Imgs/` are still guessed when neither picture is on disk. The list screen does not show the description or the release date.

A description can be long, and a folder can hold thousands of games. The list stores the rating (a float) with the name and the picture. The info screen reads the gamelist again and keeps the description only for the game that is open.

## Rating label

The art column is anchored to the bottom right, just above the footer. The rating label is centered under the cover and sits in that same place on every row, so a short cover does not drop the words onto the highlighted row. The cover is bottom-aligned to the label and keeps its aspect and its maximum size. A shorter cover leaves empty space above it. A cover with no rating still sits in that spot, so covers do not jump between rows. No art and no rating draws nothing. No art with a rating draws a plain frame in the art slot and the label in the same place above the footer. This is the EmulationStation `rating` field. It is separate from the system badge in `ratings.cfg`.

Colors are the battery fills in `theme.json`, not separate rating colors.

| Rating | Label | Theme key |
| --- | --- | --- |
| `>= 0.85` | Very Positive | `colors.batteryGreen` |
| `>= 0.80` and `< 0.85` | Positive | `colors.batteryGreen` |
| `>= 0.70` and `< 0.80` | Mostly Positive | `colors.batteryGreen` |
| `>= 0.40` and `< 0.70` | Mixed | `colors.batteryAmber` |
| `>= 0.20` and `< 0.40` | Mostly Negative | `colors.batteryRed` |
| `< 0.20` | Negative | `colors.batteryRed` |

There is no Overwhelmingly tier and no review count. Default is `#8BC34A`, `#F2C14E`, and `#E5604D`, the same fills the battery widget already uses. The battery outline and percent stay on `colors.battery`.

## Release date

`19940418T153000` is shown as April 18, 1994. The time is not shown. A January 1 date is the year only (`19940101T000000` is `1994`), because scrapers store a bare year that way. Anything else, including a dashed date or a day that month does not have, is omitted.

## Info screen

X on a highlighted game opens it. The screen shows the name in the title bar, then the system, the art, the rating label, the release date, developer, publisher, genre, players, and the description. A missing field is left out, with no blank row. A game with no metadata shows the name and the system.

Up and Down scroll the description when it is taller than the space under the fields. The scrollbar and the `Up/Down Scroll` hint appear only then. A launches the game. B returns to the list on the same row. X does nothing on a folder.
