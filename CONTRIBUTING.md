# Contributing to DreamCity

## Two repositories

| Repository | What goes there |
| --- | --- |
| DreamCity (this one) | Everything DreamCity: the languages, the compiler, the elements, the grammar VM, the editor tools, the tests. |
| [TypeDreamMoon/PCGExtendedToolkit](https://github.com/TypeDreamMoon/PCGExtendedToolkit) | The PCGEx fork. Only patches to PCGEx itself, ideally ones upstream would take. |

If a change can be made on DreamCity's side, it is made here. The fork stays small so it rebases in minutes.

## The fork

Branches:

- `main` mirrors upstream `main` and is only ever fast-forwarded to it. Nobody commits on it.
- `dreamcity` is upstream `main` plus DreamCity's patches, one commit per patch. DreamCity pins a commit of
  it in `Tools/TestHost/pcgex.json`.
- `patch/<topic>` is one patch cut from upstream `main`, for a pull request to `PCGEx/PCGExtendedToolkit`.
  Deleted once the pull request is merged or declined.

A patch commit says what it changes, why DreamCity needs it, and how it was verified -- or that it could not
be. It comes with a DreamCity test that fails without it, unless there is nothing to observe (an allow
list, a comment). Each patch is listed in the fork's `DREAMCITY.md`, with its upstream status. When upstream
merges a patch, it is dropped from `dreamcity` at the next rebase.

**Rebasing** -- roughly monthly, when upstream tags a release, or when DreamCity needs an upstream fix:

1. In `Plugins/PCGExtendedToolkit`: `git fetch upstream`, then rebase a throwaway branch made from `dreamcity`
   onto `upstream/main`.
2. `Tools/dcc.ps1 build`, then `Tools/dcc.ps1 test`.
3. All green, or every difference understood and the goldens updated on purpose: move `dreamcity` to the
   rebased commit, fast-forward `main` to `upstream/main`, push both to the fork, move the pin here, and add
   a line to the rebase log in `Docs/PCGEx.md`. Otherwise keep the old `dreamcity` and record what broke.

**The pin moves only with a green run.** A checkout on another commit is reported by
`New-DreamCityTestHost.ps1` and left alone.

## Code and tests

- Build and test in the host project (`Tools/TestHost/README.md`): `Tools/dcc.ps1 build`, `Tools/dcc.ps1 test`.
  A commit that changes behaviour comes with the tests for it, and the suite is green before it goes in.
- Goldens (`Tests/Baseline/**/*.json`) are never edited by hand. A test that differs from its golden writes
  `<name>.json.actual` next to it; read it, and rename it over the golden only if the new result is right.
  The commit that changes a golden says why the result changed.
- Tests that pin PCGEx behaviour (`DreamCity.PCGEx.*`) state what DreamCity relies on. When one fails after a
  rebase, the question is whether DreamCity still can, not how to make the test pass.

## Commits

- One topic per commit. The subject says what the commit does, in the imperative; the body says why and
  what it touches.
- No plan labels -- stage or task numbers -- in code, comments, documents or commit messages. They mean
  nothing to a reader of the code.
- Line endings are CRLF in the working tree and LF in the repository (`core.autocrlf=true`).

## Third-party code

- PCGEx is MIT-licensed (copyright Timothé Lapetite and contributors) and bundles third-party code listed in
  its `THIRD_PARTY_NOTICE.md`, Clipper2 among it. DreamCity contains no PCGEx source. Anything that ships
  PCGEx binaries ships PCGEx's `LICENSE` and `THIRD_PARTY_NOTICE.md` with them.
- Code from a repository without a license is never copied, whatever it does. Ideas and published
  mathematics can be used; code, assets and shaders cannot.
- Assets from Epic samples (City Sample and the like) are licensed for use in Unreal Engine projects only,
  and are never part of this repository.
