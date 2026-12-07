# Dream City DreamGUI

A plugin of its own, outside Dream City's: live pages over a city's screens, drawn by DreamGUI. Dream City knows nothing of
it and builds and runs without it; it needs Dream City and DreamGUI both (and, through DreamGUI, EnhancedInput and Niagara).

## Using it

Copy `Extras/DreamCityDreamGUI` into a project's `Plugins` beside Dream City and DreamGUI and enable it. An engine finds no
plugin inside another plugin's folder, and an extra plugin directory inside the project's own `Plugins` is not searched by
the editor either, though the build finds it: copy it.

Name the pages in the project's settings, *Plugins > Dream City Screens* (`UDreamCityScreensSettings`, in
`DefaultGame.ini`):

```ini
[/Script/DreamCityDreamGUI.DreamCityScreensSettings]
+Widgets=/Game/UI/WBP_StopNews.WBP_StopNews_C
BrandWidgets=((Duskmere, "/Game/UI/WBP_Duskmere.WBP_Duskmere_C"),(DailyTen, "/Game/UI/WBP_DailyTen.WBP_DailyTen_C"))
```

and every city in a game world shows them (`UDreamCityScreensSubsystem` puts a **Dream City Screens** component,
`UDreamCityScreensComponent`, on each city's actor that has none of its own). Put the component on a city's actor yourself
for settings of that city's own. A page is any DreamUI widget class; one written as a `.dui` gives its root anchors from
`(0, 0)` to `(1, 1)` and no size of its own, so it fills whatever face it is shown on.

A city's screens are the points its grammars and profiles mark with `point("screen", Size = (w, h))`, which the bake keeps
with their size (`Runtime.md`, What the asset keeps; `FDreamCityPoint::Size`) -- the library's bus shelters mark each face
of their advertisements (`Grammar.md`). Of the screens within `Reach` (40 m), those turned to the view and before it are
given pages first, nearest first, then the rest while there are pages to spare -- `MaxScreens` (6, up to 64) in all
(`DreamCity::Screens::Choose`). Each page is a DreamUI world widget a centimetre before its screen's face, as big as it at
`Density` units to the centimetre (4: a 116 by 198 cm face is a page 464 by 792), drawn by DreamUI's renderer behind what
stands before it (`DreamCity::Screens::Placement`).

Which page a screen shows (`DreamCity::Screens::PageFor`): a screen that is an ad's face too -- the library's shelters mark
each lightbox `point(("ad", "screen"), ...)` where their road lets them advertise -- and shows the picture the bake chose
there (`FDreamCityPoint::AdTable`, `Ad`), the page `BrandWidgets` gives that ad's brand, by its name in the city's brands
table (`DreamCity::Adverts::BrandOf`), so the page and the picture beneath it are of one brand; a brand given none has no page
there, the bake's picture shown alone, and no other page ever stands over a picture. Any other screen shows one of `Widgets`,
the hash of its identity, so it shows the same one every time. A screen with no page takes no page from another.

A page shows wholly up to `FadeFrom` (25 m) and fades beyond it, letting the kit's own screen beneath show through, to
nothing at `Reach`; and where more screens are turned to the view than are given pages, at the nearest of them left out --
so a screen given a page, or left to the kit's screen, is never seen to change. Every other screen is the kit's own: no
material of the city's is changed.

The console's `DreamCity.Screens.Max` and `DreamCity.Screens.Reach` (cm), 0 or more, hold every city's to theirs (below 0,
as each component says): `DreamCity.Screens.Max 0` shows the kit's screens alone.

### Boards

A board (Dream City's `Runtime.md`, A board a game writes on) shows the page `BoardWidgets` gives its anchor, and no other:

```ini
BoardWidgets=((PLAZA_BOARD, "/Game/UI/WBP_PlazaBoard.WBP_PlazaBoard_C"))
```

The page draws the board's lines itself: it says `IDreamCityScreenContent` and registers with the world's
`UDreamCityBoardsSubsystem` as it is constructed (`RegisterContent`), and its `DrawBoard` is given the board's lines and how
far they have crawled each time they move -- in the page's own type, so a game's line and the board's own look alike. A board
whose anchor names no page, or which a city has not, is a screen like the rest.

## What it costs

Each page shown is a world widget component, a canvas and a draw of its own: DreamUI batches within a canvas, never across.
The pages at once are what `MaxScreens` holds them to, as the night holds its lights to `MaxLights`; a city's screens beyond
them cost nothing more than the kit's picture they always had.

Measured on the night town (`@dreamcity/cities/Night`) at ten at night, one view down its main street, 1600 by 900, no
frame cap, each a run of its own, 600 frames once it had settled, the medians of three runs (Win64, Development, -game in
the editor's binaries; a static page, a backdrop, a band and three lines of text):

| | Game thread | GPU | Render thread |
| --- | --- | --- | --- |
| DreamGUI and the bridge off | 1.46 ms | 4.55 ms | 5.33 ms |
| DreamGUI on, the bridge off | 1.50 ms | 4.53 ms | 5.09 ms |
| the bridge on, no pages | 1.51 ms | 4.53 ms | 5.12 ms |
| 1 page | 1.61 ms | 4.58 ms | 5.52 ms |
| 6 pages | 1.61 ms | 4.54 ms | 5.72 ms |
| 20 pages | 1.65 ms | 4.57 ms | 5.40 ms |

A page costs the game thread some 0.007 ms and the GPU nothing that can be told from its noise; the render thread, what
held the frame there, went 5.1 to 5.8 ms from run to run whatever the pages, and memory 100 MB either way. A page that
moves -- tweens, text written every frame, particles, a blur -- costs more: measure it before showing many.
