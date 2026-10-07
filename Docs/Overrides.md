# What hands change

A compiled city is made again every time its text changes. What a person changes by hand is kept apart, by identity
(`Architecture.md`, identities from names and topology), so a compile makes it again as long as the city still makes
the thing it was changed on.

## Overrides

`UDreamCityOverrides` is an asset beside the city's (`<asset>_Overrides`), set on the city actor (`Overrides`). It
holds:

| | By | What |
| --- | --- | --- |
| `FDreamCityLotOverride` | lot | `Grammar`: grow it with another grammar; `Values`: lot.* values over zoning's (`height`); `bDetached`: let it go |
| `FDreamCityInstanceOverride` | piece | `Offset`: moved in its own frame; `Mesh`: another mesh; `bHidden` |

The layout -- roads, blocks, lots -- is never overridden.

`DreamCity::Project::BuildCity` grows each overridden lot with its grammar and values; `Bake` hides, swaps or moves
each overridden piece, the offset applied first, in the piece's own frame, so a piece nudged out of a wall stays nudged
out of it when its building grows taller. The asset keeps the overrides of pieces too, so a city grown at run time
changes its pieces as the bake did (`Runtime.md`). A lot let go of is baked apart (`UDreamCityData::Detached`) and the cell bake
gives it an `ADreamCityLotActor` of its own the first time -- its polygons as a static mesh, its pieces as instanced
meshes -- and never touches that actor again: it is the hands' now.

An override whose lot or piece a compile no longer makes is reported, `DCT6001` or `DCT6002`, and kept: changing a
parameter back brings it back. On the Small test town, raising every height keeps all 118 test overrides; widening the
lots' frontages, which cuts some lots differently, keeps 109 and reports the other 9.

## Hand edits in baked cells

A cell actor keeps, for each of its instanced meshes, every piece's identity, its lot, and where it was baked.
`DreamCity::HandEdits::Find` compares that with what the cell holds now: the pieces they share at either end are as they
were; in between, the longest run still where it was baked anchors the rest, and between two anchors baked pieces and
instances pair up in order -- moved -- the baked pieces left over removed and the instances left over added (an
instanced mesh keeps its order as instances come and go). A changed mesh is an edit of every piece it draws.

| Action | |
| --- | --- |
| Adopt | a moved piece gets the offset that takes where the city grows it to where it is; a removed one is hidden; a changed mesh is kept. Added pieces have no identity and stay edits |
| Revert | the cells go back to what they last baked |
| Let Go | adopts, and lets the lots of the edited pieces go: the next compile grows each into a lot actor of its own |

**Window > Tools > Dream City Hand Edits** lists every edit in the level's cells, by city, cell, kind, piece and lot,
and applies the three to the selected rows, or all of them; each is one undoable transaction, and the overrides asset is
made the first time it is needed. A bake never writes over hand edits: the city actor's Bake Into Cells opens the tab
instead, and the commandlet fails unless told `-DiscardHandEdits`.
