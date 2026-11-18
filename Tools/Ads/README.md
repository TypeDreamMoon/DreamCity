# Tools/Ads

The pictures a city's advertisements show (City.md, Adverts; Grammar.md, Adverts tables), made with an image model, packed
into an atlas, brought into a project, and named by an adverts table. Python 3.10 or later with Pillow (`pip install pillow`).

| | |
| --- | --- |
| `gen_ads.py` | makes the pictures a spec describes with a GPT-Image model, one call each |
| `make_atlas.py` | packs them into a square atlas and writes the adverts table that names them |
| `ledger.py` | sums the calls `gen_ads.py` made: how many, which failed and why, the tokens of each model |
| `specs/Town.json` | the pictures of the library's Town brands (`Library/grammars/Brands.dcg`), every one made up |
| `specs/Town_Ads1.json` | how they are packed into the first Town atlas |

Run them from a folder of your own, outside the plugin: they write where they are run.

## Making the pictures

The endpoint and the key are read from two environment variables, the process's or, on Windows, the user's:

| | |
| --- | --- |
| `IMAGE_BASE_URL` | an OpenAI-compatible endpoint, with or without its `/v1` |
| `IMAGE_API_KEY` | its key |

The key goes into the request's `Authorization` header and nowhere else: it is never printed, logged or written, and any
error text is scrubbed of it before it is shown. Never put it in a spec, a script or a commit.

```bash
python gen_ads.py --spec <plugin>/Tools/Ads/specs/Town.json --model gpt-image-2.6-sunburst --dry-run      # the prompts
python gen_ads.py --spec <plugin>/Tools/Ads/specs/Town.json --model gpt-image-2.6-sunburst --direct --max-calls 10
python ledger.py
```

- **`--max-calls`** is a hard limit on the calls one run makes; without it, none is made. A picture already there is skipped,
  so a run can be repeated without paying twice. Each picture gets a `.json` beside it: the prompt, the model, the size, how
  long it took and the tokens it used. Each call is written to the ledger before it is made, so a run stopped while it
  waits still counts it.
- **`--direct`** connects straight to the endpoint, past any system proxy. A local proxy can cut a reply of a few megabytes
  short after the picture is made: the call is paid for, and the picture lost. A busy service may still cut a reply, or
  trickle it for many minutes; **`--timeout`** is how long one call may take in all, its reply read to the end, and a run
  started again makes only what is missing.
- **Models.** `gpt-image-2.6-sunburst` makes a 1024 x 1536 picture in about 20 seconds with its defaults. `gpt-image-2.6`
  makes the same picture with `--quality low`; with its defaults it may take minutes, longer than the service waits.
  Landscape pictures take longer than portrait ones. When a service's queue stalls, stop the run and take the other.

### Writing a spec

Each item is one picture: its brand (`brand`, `word`, `category`, `colour`, `font`, as its brands table says), its
`format` (`poster` 2:3, `billboard` 2:1), where it leaves calm empty space for its words (`zone`: `top`, `bottom`, `left`),
whether a flat band of its brand's colour holds them instead (`band`: `bottom`, `top`), and its `subject`. Every prompt ends
with the spec's `style`:

- **No words in the picture.** Image models misspell; the city writes each brand's word over its picture in the brand's
  face, so it is always spelled right and can change without a new picture.
- **Restrained colour**, the brand's colour the one accent; one clear subject with a simple silhouette; generous empty space
  where the words go.
- **Nothing real**: no real brand, mark, logo or packaging print, no celebrity or recognisable person.
- **Nothing a content filter holds back.** A bar's picture shows an empty counter and a candle, not a drink: the service
  may hold such a prompt for many minutes or drop the connection instead of refusing it, and the call may be paid for.
- **Versions.** A brand's versions share their `zone` and `band`, and a light or dark ground where the words go, so a face
  can turn from one to the next while its words stand.

Look at every picture before packing it: a stray letter, a shape like a logo, a face too like someone's, are taken out by
making the picture again.

## Packing the atlas

```bash
python make_atlas.py --spec <plugin>/Tools/Ads/specs/Town_Ads1.json --gen <plugin>/Tools/Ads/specs/Town.json \
    --images out/gpt-image-2.6-sunburst --fonts <UE>/Engine/Content/Slate/Fonts --out atlas/T_Ads_Town1
```

An atlas spec lays out a square atlas of `size` texels as `grid` cells -- 4096 as 8 by 4 cells of 512 by 1024 -- each `pad`
texels in from its edges, and each ad's versions in their cells: a version named by its picture's `id` takes its picture
from `--images` and its brand, format, zone and band from the pictures' spec (`--gen`). A poster takes a cell; a billboard
spans four, 2048 by 1024. `--size`, `--out`, `--package` and `--table` say otherwise than the spec. It writes:

| | |
| --- | --- |
| `<name>.png` | the atlas, no words |
| `<name>_preview.png` | the atlas with each ad's word set in its brand's face, to look at |
| `<name>_true.png` | every version in its true proportions, worded |
| `<name>.json` | the manifest: each ad, its cells, its words' place and ink, and which model made each version |
| `<name>.dcg` | the adverts table |

## Bringing it into a project

```bash
UnrealEditor-Cmd <project> -run=DreamCityAdAtlas -Png=atlas/T_Ads_Town1.png -Package=/Game/Ads/T_Ads_Town1 -Columns=8 -Rows=4 -Pad=16
```

imports the atlas -- sRGB, compressed as a colour texture, of the world's texture group -- and makes beside it the materials
its pictures are drawn in, `MI_Ads_Town1_Paper`, `_Back` and `_Front`. Put `<name>.dcg` among the city's grammars, import it
beside its brands table, and name it: `Adverts = TownAds;`.

A 4096 texel atlas takes about 10.7 MB with its mips, compressed; a 2048 one about 2.7 MB. The library keeps one 2048 sample
(`/DreamCity/Ads/T_Ads_Town`, `Library/grammars/Adverts.dcg`); make a project's own at 4096 into its own content.

## Where the pictures came from

The manifest keeps which model made each picture. Say so where your project says where its art came from.
