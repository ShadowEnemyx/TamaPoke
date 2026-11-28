---
name: web-installer
description: 'Build, serve and test the TamaPoke browser installer in web/ (Web Serial flashing, firmware parts, sprite packs, local dev page vs public page). Use when changing web/*.html, installer-gen3.js, manifests or sprite packs, preparing a local flash of the board, or checking that the public installer has no debug controls.'
---

# Web installer

The installer flashes firmware and copies sprites to the microSD over Web Serial. It needs desktop Chrome or Edge and a USB-connected board; neither is available to an agent, so the developer does the actual flashing. An agent builds, validates and serves.

## Pages

| Page | Manifest | Purpose |
| --- | --- | --- |
| `web/index.html` | `manifest.json` | Public installer for the tracked upstream firmware `1.36.2`, no debug controls |
| `web/release-gen3.html` | `manifest-gen3.json` | Local copy of the public flow |
| `web/dev.html` | `manifest-local.json` | Fork local debug build (`<FW_VERSION>-local`, currently `0.1.0-local`) with click-driven diagnostics |
| GitHub Pages site (fork firmware, e.g. `0.1.0`) | generated `manifest.json` | Built by `tools/build_pages.sh` from `web/index.html` for every push to `johan`; firmware parts named `tamapoke-<FW_VERSION>-<branch>-<shortsha>-*.bin` |

## Workflow

```bash
bash tools/build_web_local.sh --check   # compile + validate, changes nothing; version comes from TamaPoke.ino
bash tools/build_web_local.sh --no-sprites # firmware parts only (also valid with --check)
bash tools/build_web_local.sh           # refresh the four local firmware parts and the Gen-3 pack
python3 -m http.server 8000 --directory web
make build-dev                          # same build as --no-sprites, with an arduino-cli check (SPRITES=1 repacks too)
make server-dev                         # serves web/ on 127.0.0.1:PORT; refuses when the local firmware is not built, warns when older than the sources
```

Everyday flow: `make build && make server` builds the same branded page and release firmware as GitHub Pages into `_site` (via `tools/build_pages.sh`; a tree with uncommitted changes is tagged `-dirty` in the page and firmware file names) and serves it at `http://127.0.0.1:PORT/`. The packs in `_site` are copied from `web/*.pak` (never repacked); the SD keeps its sprites, so send them from the page only on a first install or when they change. `make server` refuses when the site is not built and warns when it is older than the sources. Debug flow: `make build-dev && make server-dev` and `/dev.html`.

The dev build writes the four `web/firmware/tamapoke-<version>-local-*.bin` parts (gitignored) and, only with `SPRITES=1` (or without `--no-sprites`), rewrites the tracked `web/sprites-gen3-update.pak`; check `git status` afterwards. The servers run in the foreground (developer use); agents start them as a detached background process and stop them when done. They need the one-time arduino-cli setup (firmware-development skill).

Then the developer opens `http://127.0.0.1:8000/` (`/dev.html` for the debug flow) in Chrome or Edge and flashes with **Erase device off** (erasing deletes the pet's save). The server must keep running while flashing. Start it as a detached background process and stop it when done.

## GitHub Pages

`.github/workflows/pages.yml` runs `make test`, then `tools/build_pages.sh`, then deploys the result on every push to `johan` (or manually via workflow_dispatch). The script compiles the public release profile (`TAMAPOKE_GEN3_RELEASE`) and assembles the site (`index.html` with a commit-pinned manifest and script URL, `installer-gen3.js`, the two sprite packs, the four firmware parts, `build-info.json`, `.nojekyll`).

The script also brands the generated page as the johan fork build (title, upstream base version and commit, links to the repository, changelog and upstream) with guarded substitutions; `web/index.html` stays the unbranded upstream-style page.

```bash
make pages-check                                   # compile + assemble + guards in a temp dir (needs Arduino CLI)
bash tools/build_pages.sh                          # writes _site (gitignored)
bash tools/build_pages.sh --assemble-only <dir>    # no compile; <dir> = arduino-cli build output with the 4 parts
python3 -m http.server 8000 --directory _site
```

The guard fails the build when the site contains anything outside the expected file list or the strings `TAMAPOKE_LOCAL_TEST`, `TESTMON`, `TESTEVO`, `manifest-local`, `dev.html`. `dev.html`, `manifest-local.json`, `manifest-gen3.json`, historical firmware and `sprites-gen2-update.pak` never go public.

### Checking a deploy (read-only, no `gh`)

After the developer pushes, check the run and the live site with `curl`:

```bash
curl -s "https://api.github.com/repos/johanvanhelden/TamaPoke/actions/runs?per_page=3"   # status/conclusion per run
curl -s https://johanvanhelden.github.io/TamaPoke/build-info.json                      # commit, firmware_version, upstream_base
curl -s https://johanvanhelden.github.io/TamaPoke/manifest.json                        # part paths carry the tag
```

The live `build-info.json` commit must equal the pushed commit. `dev.html` and `manifest-local.json` must return 404 on the live site. If a run fails, read the failed step in the run's log page (the first run showed that the compile step and library names work).

## Rules

- Full install = firmware + `sprites.pak` + `sprites-gen3-update.pak`, in that order. No `sprites-gen3-full.pak`.
- Public pages never contain debug controls; `tests/web_serial_tests.mjs` guards the dev page script (`make test`).
- Do not enable or switch GitHub Pages, push, run the workflow or tag a release; the developer does that. The `johan` Pages workflow itself is approved.
- Validate with `tools/validate_web_build.py` (invoked by the build scripts) after changing packs or manifests.
