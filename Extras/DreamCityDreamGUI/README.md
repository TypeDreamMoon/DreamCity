# Dream City DreamGUI

A plugin of its own, outside Dream City's: live pictures over a city's screens, drawn by DreamGUI. Dream City knows nothing of
it and builds and runs without it; it needs Dream City and DreamGUI both.

**Not built yet.** It is written against DreamGUI's `UDreamWorldWidgetComponent` (`Core/DreamWorldWidgetComponent.h`:
`SetWidgetClass`, `SetBackend`, `SetUseDesignSize`, `SetDrawSize`, `SetWidgetOpacity`), read but not linked: build it
against the DreamGUI you use before shipping it, and measure what a screen costs there.

## Using it

Copy `Extras/DreamCityDreamGUI` into a project's `Plugins` beside Dream City and DreamGUI -- an engine finds no plugin
inside another's folder -- or name `Extras` in the project's `AdditionalPluginDirectories`. Put a **Dream City Screens**
component (`UDreamCityScreensComponent`) on a city's actor and give it `Widgets`, the DreamUI widget classes its screens
show.

A city's screens are the points its grammars and profiles mark with `point("screen", Size = (w, h))`, which the bake keeps
with their size (`Runtime.md`, What the asset keeps; `FDreamCityPoint::Size`). At each of the `MaxScreens` nearest the view
(6, up to 32), within `Reach` (40 m), the component stands a world widget a centimetre in front of the screen's face, as big
as it, drawn by DreamUI's renderer behind what stands before it, fading out from `FadeFrom` (25 m); which of `Widgets` a
screen shows is the hash of its identity, so it shows one every time. Every other screen is the kit's own: no material of
the city's is changed.

## What it costs

Each screen shown is a widget component, a canvas and a draw of its own: DreamUI batches within a canvas, never across, so
the screens shown at once are what `MaxScreens` holds them to, as the night holds its street lights to `MaxLights`. A city's
screens beyond them cost nothing more than the kit's picture they always had.
