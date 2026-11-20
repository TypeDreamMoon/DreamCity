# What hands change

A compiled city is made again every time its text changes. What a person changes by hand is kept apart, by identity
(`Architecture.md`, identities from names and topology), so a compile makes it again as long as the city still makes
the thing it was changed on.

## Overrides

`UDreamCityOverrides` is an asset beside the city's (`<asset>_Overrides`), set on the city actor (`Overrides`). It
holds:

| | By | What |
| --- | --- | --- |
| `FDreamCityLotOverride` | lot | `Grammar`: grow it with another grammar; `Values`: lot.* values over zoning's (`height`); `bDetached`: let it go; `bClaimed`: claim it for a building made by hand; `Outline`: grow it on an outline a hand drew ([Reshaping a lot](#reshaping-a-lot)) |
| `FDreamCityInstanceOverride` | piece | `Offset`: moved in its own frame; `Mesh`: another mesh; `bHidden`; and `Lot`, the lot it stood on, to say why it went if it goes |
| `FDreamCityStationOverride` | station | `Share`: where along its line it stands, moved by hand in the viewport ([Transit.md](Transit.md#moving-a-station-by-hand)) |
| `FDreamCityKeptStreet`, `FDreamCityKeptArea` | small road, block | the small roads the fills laid, kept as they were, and the blocks they were kept with: [Small roads kept](#small-roads-kept) |

What hands hold of the layout: a station's place along its line; the small roads a hand kept, and where a hand moved their
points; and a lot's outline, reshaped. The roads drawn by hand are the level's splines and the text's lines, and a block is where
its roads put it: moving a road, drawn or kept, is moving the block. What a hand moved of the roads the city lays its `.dct`
keeps itself, as edits ([Roads moved in the text](#roads-moved-in-the-text)).

`DreamCity::Project::BuildCity` grows each overridden lot with its grammar and values; `Bake` hides, swaps or moves
each overridden piece, the offset applied first, in the piece's own frame, so a piece nudged out of a wall stays nudged
out of it when its building grows taller. A piece laid with `Fit = Deform` where its scope is bent is surface once baked
(`Project.md`, Baking), not an instance, so a hand cannot pick it up in a cell or the preview; an override of its
identity -- made before the grammar said `Deform`, or written in the asset -- still hides it, gives it another mesh, or
moves it, the offset applied in the piece's own frame before the mesh is bent. The asset keeps the overrides of pieces too, so a city grown at run time
changes its pieces as the bake did (`Runtime.md`). A lot let go of is baked apart (`UDreamCityData::Detached`) and the cell bake
gives it an `ADreamCityLotActor` of its own the first time -- its polygons as a static mesh, its pieces as instanced
meshes -- and never touches that actor again: it is the hands' now.

A lot **claimed** (`bClaimed`) stays where generation put it -- its identity, its footprint, the streets it faces, its
place among its neighbours -- and the city grows nothing on it: its grammar is none, `lot.claimed` is 1 and `lot.height` 0.
With no height there is no shared wall to leave to it (`Layout.md`, Lots): a neighbour that builds against it builds its own
wall, whole. The land under it is the block's ground as before, for a building made by hand to stand on. Unlike a lot let go
of, nothing of the building the city would have grown is kept; clearing the claim gives the lot back to the generator, and
the next compile grows it again. A claim of a lot a compile no longer makes is reported as `DCT6003`, and kept.

A city follows its overrides in the editor. An edit to the asset that lands (not a value still being dragged), an
undo or a redo of one, and the Hand Edits tab's Adopt and Let Go only mark the cities that keep their overrides there
(`DreamCityReevaluation.h`); at the end of the frame each city marked is made again once, however many changes marked
it -- compiled into its asset, and baked into cells again when its preview is off -- so one Ctrl+Z is one remake, and
nothing is compiled inside an edit or an undo. The overrides and everything else hands set are properties written
after `Modify()`, inside the transaction; what is made from them is not, and is made again instead.
`bRemakeWhenOverridesChange` on the city actor turns this off for a city too big to compile on every change.

An override whose lot or piece a compile no longer makes is reported, `DCT6001` or `DCT6002` (`DCT6003` for a claim,
`DCT6004` for a station), and kept: changing a parameter back brings it back. On the Small test town, raising every height keeps all 118 test overrides; widening the
lots' frontages, which cuts some lots differently, keeps 109 and reports the other 9.

### Following a lot or a piece by place

A fill's roads laid with other parameters -- an organic, fields or tensor fill's (`Fills.md`), whose identities are only
promised while its parameters stay -- cut the same land into lots of other identities, and every override on them would go.
So each override keeps an anchor (`FDreamCityOverrideAnchor`): where its lot or piece stood when a bake last found it -- a
lot's footprint's centroid, its area and its district; a piece's origin, its largest scale and its slot. The editor's
compile and the commandlet write it after each bake (`DreamCity::Project::AnchorOverrides`), where it moved a metre or
more, and the asset is saved again.

An override whose lot a compile no longer makes then follows the lot that stands where it stood: of its district, its
centroid within 8 m, its area between half and twice, the nearest that no override of its own identity holds and no other
override follows, the overrides taken in the order of their identities (`DreamCity::FollowLots`). An override whose piece is
gone follows a piece of its slot within 2 m, its scale between half and twice, on the lot it stood on where that is still
made, or on the lot that lot's override follows, else on any (`FollowPieces`). It applies to that one as that one's own --
its grammar, values, claim or letting go; its offset, mesh or hiding -- and is said, `DCT6005` (info), instead of gone. Its
identity is not written over: changing the parameters back makes its own lot or piece again, and it applies to that. What
follows what is kept in the asset (`UDreamCityData::Followed`): a plot whose claimed lot is gone stands on the lot its claim
follows, and growing a lot again at run time finds a piece's override under the piece it follows. The report of what a
compile kept counts the overrides that follow as made again, and says how many.

## What a compile keeps

`DreamCity::Project::Survival(Before, After, Overrides)` compares a built city with its asset as last baked: of the
nodes, sub-edges, blocks, lots and pieces the bake made, how many are made again, by identity; and of the overrides,
which are made again and why each of the others is not:

| | |
| --- | --- |
| block gone | its lot's block is gone: a road now crosses it, or no longer parts it from a neighbour |
| lot cut again | its lot's block is there, cut into lots another way |
| lot gone | a piece whose lot is gone |
| building grown without it | a piece whose lot is there, grown without it: another height, grammar or kit |
| not in the last bake | nothing says where it was |

The commandlet and the city actor's Compile print it before they bake over an asset baked before (`Since the last bake:
made again 100% of 70 blocks, 97.3% of 338 lots, ...; 12 of 14 overrides (lost: 2 lot cut again)`).

## Hand edits in baked cells

A cell actor keeps, for each of its instanced meshes, every piece's identity, its lot, and where it was baked. Only
the lots' pieces are looked at: what the street profiles placed (`StreetPieces`) is the profile's to change, and a bake
sets it again as the profile places it.
`DreamCity::HandEdits::Find` compares that with what the cell holds now: the pieces they share at either end are as they
were; in between, the longest run still where it was baked anchors the rest, and between two anchors baked pieces and
instances pair up in order -- moved -- the baked pieces left over removed and the instances left over added (an
instanced mesh keeps its order as instances come and go). A changed mesh is an edit of every piece it draws.

| Action | |
| --- | --- |
| Adopt | a moved piece gets the offset that takes where the city grows it to where it is; a removed one is hidden; a changed mesh is kept. Added pieces have no identity and stay edits |
| Revert | only selected edits go back to what was last baked; unselected edits stay pending |
| Let Go | adopts, and lets the lots of the edited pieces go: the next compile grows each into a lot actor of its own |

**Window > Tools > Dream City Hand Edits** lists every edit in the level's cells, by city, cell, kind, piece and lot,
and applies the three to the selected rows, or all of them. Adopting updates only those rows' baked baseline. A partial
mesh selection splits its instance group so other rows retain their pending mesh edits. Pieces are told apart by their
order, so when what an action leaves would be matched differently -- two pieces swapped, one moved onto where another
was baked -- just those pieces are split off, an instanced mesh each, and the rest stay one instanced mesh however
large the group; the next bake groups them again. Each action is one undoable transaction, and the overrides asset is
made the first time it is needed. A bake never writes over hand edits: the city actor's Bake Into Cells opens the tab
instead, and the commandlet fails unless told `-DiscardHandEdits`.

## Small roads kept

A city's fills lay its small roads anew from each block's outline: move a main road and the grid of a block beside it may
turn, its lanes laid elsewhere, the buildings on them with them. **Keep Small Roads** on the city actor keeps them as they
were last baked (`UDreamCityData::FilledStreets`, `FilledAreas`) in its overrides (`KeptStreets`, `KeptAreas`): each small
road, by identity, its centreline, which fill laid it -- a block's own, or a patch's of a patchwork -- and whether each of
its ends met its block's outline; and each block filled, as it lay, with its patches. A city baked by a DreamCity from
before small roads were kept has none of them to keep until it is compiled again, and says so
(`UDreamCityData::KeepsFills`); one none of whose districts fills its blocks says it has nothing to keep, and no overrides
are made for it.

From then on a block that lies at least half within the kept blocks of its fill is not filled again
(`DreamCity::Kept::IsKept`): it takes the kept roads that lie in it, met to it as it now lies (`DreamCity::Kept::Adapt`).
Each is cut where it crosses the block's outline or a hole of it more than a centimetre from a point of its own -- a point
that near the outline lies on it, and is the road's, to the last bit -- a road cut in several keeping its identity for its
first piece, the rest H(Edge, its identity, "kept", k) in order along it; and each end that met the outline when it was kept and
no longer does -- the road round the block moved away -- is carried on along its last stretch to the outline, else straight
to the nearest point of it, within 40 m. What lies inside the block is left as it was, to the centimetre; a piece the block
cut off a road shorter than 5 m is left out, a whole road however short stays; a patchwork's patches are its kept ones. The roads then go on as a fill's do, ends joined and obstacles met.
A block mostly outside the kept ones is filled as ever, round the kept roads that cross it, which stay: a road its fill lays
that runs alongside one of them -- a third of it within half a fill's room of it -- is left out.

An end a hand locks (`bStartLocked`, `bEndLocked` on a kept road, in the overrides' Details) stays where it is: where the
outline moved off it, it is left there and said (`DCT5802`), and nothing joins it to a road nearby. An end nothing meets
within reach is said too (`DCT5803`). **Replan Small Roads** lets the kept roads go where whatever else is selected in the
level stands, the box of it in plan, or everywhere with nothing else selected (`DreamCity::Kept::Replan`): every kept block
the box touches and every kept road wholly in it go, so those blocks are filled again -- round a kept road crossing the box's
edge, which stays, so the blocks beyond it are left alone -- and the city is compiled again. Let go everywhere, a city fills
its blocks as if nothing had been kept (`DreamCity.Layout.KeptStreets.KeptBlocksMeetTheirRoadsAsTheyMove`). Where nothing
moved, a city kept everywhere is the city it was to the last bit, every road and lot
(`DreamCity.Layout.KeptStreets.KeptOrDrawnWhereNothingMovedTheCityIsTheSameToTheBit`).

Kept roads are the fills' and nothing else's: a road drawn by hand is the level's, and the grid alleys of a kept block are not
kept.

**Moving their points.** With a city actor selected, each point of its kept small roads within 500 m of the view is a handle in the
viewport, 1.5 m over the street there, picked with a click and dragged with the move tool in plan
(`DreamCityStationHandles.h`). Let go, the point moves in the overrides -- and every point of every kept road that stood where it
stood, so a junction of them moves whole, its roads with it -- in one undoable step, and the city is made again
(`DreamCityEditor::MoveKeptPoint`). An end moved stays met to its block where it still lies on the edge of a kept block; one
moved off it is locked where the hand put it, as `bStartLocked` would.

## Small roads drawn by hand

Small roads can be drawn as the main roads are: Dream City splines in a folder of the level that the city's network reads
with `streets()` (`City.md`), `HandStreets = streets("Town/Streets", Class = Local);`. Each is laid as a kept road is, in
the blocks it lies in, by the fill of those blocks -- its `Infill` where the statement says `Infill = true` -- the fill's
own roads laid round it and none along it: a road the fill would lay under its identity is the hand's, and one running
alongside it -- a third of it within half a fill's room -- is left out. A road drawn new is `H(Edge, H(Source, guid),
"street")`, from its spline's identity, and its ends meet its block's edge wherever they come within a road's room of it,
unless they lie on another small road drawn or kept; one drawn across several blocks keeps its identity in the block its
first point lies in, its pieces in the others `H(Edge, its identity, "drawn", block, k)`. Roads drawn by hand are the
level's, never a fill's to keep (`DreamCity.Layout.DrawnStreets.TheFillLaysItsRoadsRoundAStreetDrawnByHand`).

**Draw Small Roads As Splines** on the city actor draws the small roads its fills laid, as last baked, as splines in the
folder `<city>/Streets`, in the blocks the box of whatever else is selected touches -- or everywhere with nothing else
selected and no more than 500 roads (`DreamCityEditor::DrawSmallRoadsIn`). Each is of its road's class, its points straight
ones where its fill laid them, and holds in its own identity the road's, the fill that laid it and which of its ends met its
block's edge (`DreamCity::Kept::DrawnGuid`); a copy of one is a new road, as any copy is. Their blocks are kept in the
overrides, so their fills lay nothing again, and any of their roads kept there before goes from there; a street along a
landmark's ground follows the ground and is kept, not drawn. A .dct with no `streets()` reading the folder is given one in
its network. From then on the splines are shaped, added to and deleted by hand as any spline is, and the city is compiled
again as for any change to the level (`DreamCity.Editor.SmallRoads.DrawnAsSplinesTheyLeaveTheTownAsItWas`,
`DreamCity.Layout.DrawnStreets.SmallRoadsDrawnFromTheFillsLeaveTheCityAsItWas`). Without the editor:

    UnrealEditor-Cmd <project> -run=DreamCityDrawRoads -City=<file> -Streets [-Box=x0,y0,x1,y1] [-Write [-Anyway]]

draws them the same way, from the city as it builds now rather than as it was last baked, in the box in metres, builds the
city from the splines and writes only where its lots are the lots it had -- saying, else, which are cut otherwise, and
writing all the same with `-Anyway`.

## Roads moved in the text

Kept roads freeze their blocks: what the fills would lay there now is not laid. A city's `edits { ... }` (`City.md`) keep
what a hand moved instead as how it differs from what the city lays, by identity, and the city lays everything as ever and
applies each edit where what it moves is made (`DreamCityRoadEdits.h`, `FDreamCityDefinition::RoadEdits`), so a change upstream
-- another cell, another road round the block -- lays the city anew and the edits on it again:

- **A road a fill laid, taken out**, as the fill lays it in its block, before its ends are joined, so the fill's others are
  joined as if it had not been laid (`DreamCity::RoadEdits::TakeOutRoads`); **or bent**, once they are joined and the fill's
  roads kept as it laid them (`FDreamCityLayout::Filled`; `BendRoads`): each bend a point `Along` the road as kept from its
  first point, `Left` of it -- a point of the road's own moved where one stands there, else a point added
  (`DreamCity::RoadEdits::Bend`) -- that moves the road only between the roads it meets either side of it, which stay where
  they meet it. Every block a patch or an Infill fills after it is found along the road as bent.
- **A junction moved**, once the roads are fused and before the pipeline runs, or, one the layout merges from junctions near
  each other, once it is merged (`DreamCity::RoadEdits::MoveJunctions`): each point of a road at it between it and its next
  junction moved by as much of the move as it lies near it, along the road as fused. Where a road drawn by hand runs through
  it, it slides along that road, as near as that road comes to where `By` puts it; where roads drawn by hand meet or end there,
  it moves only as they are drawn. In a network a patch's or an Infill's blocks are found in, the roads that moved with it are
  written back as they then run (`MoveJunctionsAndRoads`), so the patch or the Infill lays its roads against them, and every
  network after is fused from them.
- **A small road added**, `street`, laid as one `streets()` reads is ([Small roads drawn by hand](#small-roads-drawn-by-hand)).

An edit moves geometry and never an identity: the road keeps its fill's identity, the junction its own, and the blocks and lots
that hang off them theirs, so overrides on them stay on them; only the blocks the edit reaches are cut again
(`DreamCity.Layout.RoadEdits.AJunctionMovedStandsWhereItWasPutAndEveryIdentityStays`,
`DreamCity.Layout.RoadEdits.ABentRoadRunsThroughItsPointsAndIsHeld`). A road an edit bends, and every road at a junction one moves,
is held (`FDreamCityParentEdge::bHeld`): the pipeline leaves it as it leaves a road drawn by hand -- never out, moved only where
told `Hand` -- and treats the roads round it as it treats those round one
(`DreamCity.Layout.RoadEdits.AnEditedRoadIsHeldByThePipeline`). For its block and its junctions it runs from junction to
junction, not along the stretches the hand gave it: a grid beside a road bent runs as it ran, and the junctions at it are
merged as they were, so the roads that met there meet there still and an edit of that junction still finds it
(`DreamCity.Layout.RoadEdits.ARoadBentLeavesTheRoadsAtItsJunctionAsTheyMetAndOneMovedThereTakesThemAll`). An edit that would make a road cross another, leave its block or a
hole of it, cross itself, or run less than a metre to its next junction is left out and said (`DCT5212`).

An edit whose road or junction the city no longer makes -- an organic, fields or tensor fill laid with other parameters numbers
its roads anew -- follows the one that stands where its own stood, and says so (`DCT5211`): a road of its fill whose line passes
within the edits' `Near` (8 m) of where its own's middle stood, running within `Turn` (20 degrees) of the way it ran, the nearest
that no edit names; a junction that a road a fill laid reaches within `Near` of where its own stood. A road's edit is followed
in the block where its road stood, a junction's in the network the city is laid out from once its junctions are merged. One
that follows nothing is said
(`DCT5210`) and kept: changing the parameters back applies it again
(`DreamCity.Layout.RoadEdits.AnEditWhoseRoadIsGoneFollowsTheRoadWhereItStoodOrIsSaid`). Edits are applied in the order of their
identities, so the city they make does not turn on how the text lists them, and a city with none is the city it was to the bit
(`DreamCity.Layout.RoadEdits.EditsInAnyOrderGiveOneCityAndNoneTheCityAsItWas`).

A tool writes them as a hand would (`DreamCityDctPatch.h`): each edit on a line of its own in the city's `edits`, the block
made at the city's end with the first and gone with the last, a `//` note after each saying in words what it moves, which
the tool writes again with it -- every other comment is the hand's, and stays; and a road the text draws with `line(...)`
moved, a point added or taken out, where its points are written, a point not written as numbers alone left to the hand. Only
the span changed is written: comments, blank lines and line endings stay as they were
(`DreamCity.City.DctPatch.APointOfARoadDrawnInTheTextIsMovedWhereItIsWritten`,
`DreamCity.City.DctPatch.TheEditsAreWrittenEditByEditAndReadBackAsWritten`).

## Reshaping a lot

A lot can be grown on an outline a hand draws instead of the one the city cut. **Reshape Lot by Hand**, in the context menu of a
city's building, preview or cell or of its ground, stands a plot on the lot (`ADreamCityPlotActor::bReshapes`) whose closed spline
is the lot's outline, its corners straight, and keeps the outline in the city's overrides (`FDreamCityLotOverride::Outline`).
Shape the spline in the viewport -- move, add or remove its points -- and, let go, the plot's footprint is the lot's outline
(`DreamCityEditor::ReshapeFromPlot`) and the city is made again. The plot stays where it is put: it does not follow the lot, as
a claiming plot does, and says only whether the city still makes the lot.

The city grows the lot as itself -- its identity, its grammar, its values, its height -- on that outline (`DreamCity::Lots::Reshape`):
each new edge that runs along one of the lot's old edges keeps what the city said of it -- its category, a front still a front,
its tags, the wall it shares -- and every other is a side sharing nothing. The lots beside it give way
(`DreamCity::Lots::GiveWay`): each that overlaps it keeps the largest piece of itself outside it, its edges as those of a reshaped
lot; one left less than a tenth of its ground, or less than 20 m2, goes, said (`DCT6006`, an Info). Of two lots reshaped, the
earlier keeps what both drew. Deleting the plot, or Give the Lot Back to the City, clears the outline, and the city grows the lot
on its own outline again (`DreamCity.City.Overrides.AReshapedLotIsGrownOnItsOutlineAndItsNeighbourGivesWay`,
`DreamCity.Editor.Plots.AReshapingPlotDrawsItsLotsOutline`).

## Claiming a lot

A generated building can be given up for one made by hand. Select the city, or a baked cell of it, and right-click the building
in the viewport: **Claim Lot ... for a Building Made by Hand** (the actors' context menu, Dream City section). The lot under the
cursor -- the lot of the city's asset whose footprint holds the point clicked, else the nearest within 3 m; never a landmark's,
whose building is by hand already -- is claimed (`bClaimed`, above), and a Dream City Plot (`City.md`, Plots) is placed on it, in
the city's level and for the city, in one transaction: the override is made in the overrides asset beside the city's, the city is
made again without the building, and one undo takes both away.

The plot stands for the lot, not for ground of its own (`ClaimedLot`; it is no landmark). It is placed at the lot's centre on
the lot's ground, turned along its front, and draws the lot's outline; what is attached to it -- the building made by hand --
goes where the lot goes. Every time the city is made again, the plot goes to the lot as it is cut then, and says how the lot
stands in its label, in the details and in its colour:

| `LotState` | |
| --- | --- |
| claimed | the city makes the lot and has it claimed: the plot stands on it |
| its lot is gone | the city no longer makes the lot (`DCT6003`), nor one like it where it stood that the claim could follow: the plot stays where the lot was, and the claim is kept |
| its lot is not claimed any more | the claim was cleared in the overrides: the city grows a building on the lot again, and the plot stays where it was |

The lot goes back to the generator by deleting the plot, or by **Give the Lot Back to the City** in the same context menu or in
the plot's details: the claim is cleared (an override that holds nothing else is removed), the plot is removed, and
the city grows the lot again. All are one transaction. A claim that another plot also makes is not cleared by deleting one of
them. A copy of a claimed plot is a plot drawn, its claim not copied. A claimed plot is not read by the city as a landmark; moving
it by hand changes nothing until the city is made again, when it goes back to its lot (`DreamCity.Editor.Plots.*`). Its details
show the lot it claims and its `LotState`, not the shape, setback and stand-in a plot drawn has; a plot drawn shows no lot.
