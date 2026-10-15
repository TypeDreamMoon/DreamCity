# What hands change

A compiled city is made again every time its text changes. What a person changes by hand is kept apart, by identity
(`Architecture.md`, identities from names and topology), so a compile makes it again as long as the city still makes
the thing it was changed on.

## Overrides

`UDreamCityOverrides` is an asset beside the city's (`<asset>_Overrides`), set on the city actor (`Overrides`). It
holds:

| | By | What |
| --- | --- | --- |
| `FDreamCityLotOverride` | lot | `Grammar`: grow it with another grammar; `Values`: lot.* values over zoning's (`height`); `bDetached`: let it go; `bClaimed`: claim it for a building made by hand |
| `FDreamCityInstanceOverride` | piece | `Offset`: moved in its own frame; `Mesh`: another mesh; `bHidden`; and `Lot`, the lot it stood on, to say why it went if it goes |

The layout -- roads, blocks, lots -- is never overridden.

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

An override whose lot or piece a compile no longer makes is reported, `DCT6001` or `DCT6002` (`DCT6003` for a claim), and
kept: changing a parameter back brings it back. On the Small test town, raising every height keeps all 118 test overrides; widening the
lots' frontages, which cuts some lots differently, keeps 109 and reports the other 9.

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
