# Kits

A grammar places kit pieces by slot: `mesh(Kit.Window)` asks its kit for the slot `Window`, its size and how its mesh
sits. A `.dck` file lists those slots. `DreamCity::Dck::Compile(Source, Meshes)` (`DreamCityCompiler`) compiles one
file to its kits, with its diagnostics; `Meshes` answers `Size = auto` and `Pivot = auto` from the meshes' bounds --
the loaded assets in the editor and the commandlet, a table in tests.

```text
// The Kyoto kit: posts, doors, panels and tiles, sized by hand.
kit "@dreamcity/kits/Kyoto_A"
{
    /// Posts are modelled with their origin at the foot of their centre line.
    Post        { Mesh = "/Game/Kyoto/SM_Post";     Size = (12cm, 280cm, 12cm); Pivot = (6cm, 0, 6cm); }
    NorenDoor   { Mesh = "/Game/Kyoto/SM_Noren";    Size = (182cm, 220cm, 6cm); }
    ShojiPanel  { Mesh = "/Game/Kyoto/SM_Shoji";    Size = auto; Pivot = auto; }
    KoshiWindow { Mesh = "/Game/Kyoto/SM_Koshi";    Size = (91cm, 280cm, 8cm); Forward = -Y; Up = Z; }

    category Window = { KoshiWindow: 3, ShojiPanel };
}
```

A kit is named by its package, the string a grammar's `Kit` names it by; a file may hold several. Statements and
values are written as in `.dct` (`City.md`).

## Slots

A slot is measured in its scope's axes: X along the face, Y up it, Z out of it.

| Property | |
| --- | --- |
| `Mesh` | the static mesh's path; none leaves the slot a box of its size |
| `Size` | `auto`, a length along X, `(x, y)` or `(x, y, z)`; what is not given comes from the mesh's bounds |
| `Pivot` | `auto` or `(x, y, z)`: where the mesh's origin sits, from the box's minimum corner; the bounds say it when not given |
| `Forward`, `Up` | the mesh's axes that run along the face and up it: `X`, `Y`, `Z`, `-X`, `-Y` or `-Z` (default `X` and `Z`); out of the face is Forward x Up |

`Size = auto` and `Pivot = auto` read the mesh's bounds turned into the scope's axes, so a mesh modelled lying down
or facing the other way is measured as it will stand. Without a mesh, or with nothing to read meshes from, `auto` is
an error (`DCK8001`); with meshes to read, a mesh that is not there is one too (`DCK8002`).

A **category** is a weighted set of slots, `{ A: 3, B }`, a weight defaulting to 1; a grammar that names it gets one
of its slots, drawn per scope.

The syntax proposal's other slot words -- `Scalable`, `Tileable`, `Mirrorable`, `Flip`, `Tags`, `Material` -- and
arguments to the kit are accepted and left out with a warning (`DCK2091`); a kit imports nothing yet (`DCK2090`).

## Codes

| Code | | Code | |
| --- | --- | --- | --- |
| DCK1001 | unknown character | DCK2005 | missing name or argument |
| DCK1002 | string not closed | DCK2006 | wrong kind of value |
| DCK1003 | comment not closed | DCK2007 | property given twice |
| DCK1004 | malformed number or unknown unit | DCK2010 | dimensions do not match |
| DCK1005 | unknown escape | DCK2040 | not allowed where it stands |
| DCK1010 | expected a token | DCK2090 | import not resolved (warning) |
| DCK1011 | unexpected token | DCK2091 | not supported yet: left out (warning) |
| DCK2001 | no kit | DCK8001 | `auto` with no bounds to read |
| DCK2002 | slot or category declared twice | DCK8002 | no mesh at the path |
| DCK2003 | unknown name or slot | | |
| DCK2004 | unknown property or statement | | |
