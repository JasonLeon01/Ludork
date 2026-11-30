# Ludork website and documentation

English | [简体中文](README_zh_CN.md)

The `gh-pages` branch owns the website, versioned Markdown and images. Keep it in a separate worktree; editor and engine sources remain on `main`.

## Develop and publish

Use the Node.js version required by [`__default__/package.json`](__default__/package.json), then run:

```sh
npm ci --prefix __default__
git config --local core.hooksPath .githooks
npm run dev --prefix __default__
```

| Task | Command |
| --- | --- |
| Build on Windows | `build_docs.bat` |
| Build on macOS/Linux | `sh build_docs.sh` |
| Preview the build | `npm run preview --prefix __default__` |

Both build scripts call `build_docs.mjs`. Edit frontend sources in `__default__`, development Markdown in `documents/trunk/docs`, and original source images in `documents/trunk/images-raw`; leave release snapshots under `documents/<major.minor>` unchanged. Do not hand-edit generated HTML, assets, search indexes or converted `documents/trunk/images` files.

`convert_docs_images.mjs` runs automatically during `build_docs.mjs` (including the `pre-commit` hook) and `build_docs_release.mjs`, and can also be run directly with `node convert_docs_images.mjs` (pass `--force` to reconvert all images, or a version name). For each target version under `documents/` (default `trunk`), it converts `.png` files in `documents/<version>/images-raw` to lossless `.webp` (and `.jpg`/`.jpeg` to quality-90 `.webp`) under `documents/<version>/images`, copies `.webp`/`.svg`/`.gif` as-is, removes stale outputs when raw files are deleted, and checks that Markdown image links under `documents/<version>/docs` resolve to `documents/<version>/images`. During `npm run dev --prefix __default__`, the Vite dev server resolves requests under `documents/<version>/images/` by file timestamp across both `images/` and `images-raw/`, serving newer `.png`/`.jpg` raw assets or `.webp` outputs transparently without running a build first. When conversion is needed, `convert_docs_images.mjs` uses `cwebp`, Python Pillow, or `ffmpeg`. Stage changes under `documents/trunk/images-raw` and `documents/trunk/docs`; the `pre-commit` hook generates and stages `documents/trunk/images` in the same commit.

To create a release snapshot, run `build_docs_release.bat 1.0` on Windows or `sh build_docs_release.sh 1.0` on macOS/Linux. These entry points call `build_docs_release.mjs` with one `major.minor` version, using decimal components without leading zeros, a `v` prefix or a patch component. The script syncs `documents/trunk/images`, normalises `documents/trunk` text, copies the complete `documents/trunk` directory into `documents/<version>`, registers it in `versions.json`, then builds the site. All languages, navigation, images, About and notices are copied. Snapshot sources must be ordinary files and directories; symbolic links are rejected. An existing directory or registered version is rejected; snapshots cannot be overwritten. If copying or building fails, the script removes only the new snapshot and restores the version list. Run it manually when releasing; it does not stage, commit or push changes.

Continue all content changes in `documents/trunk` after creating a snapshot. Later site builds read release content without changing it; shared frontend code, HTML entries and generated indexes are rebuilt for all versions.

Text files on this branch use LF, enforced on Git checkout by `.gitattributes`. Before reading `versions.json`, checking commit inputs or starting Vite, `build_docs.mjs` removes leading UTF-8 byte order marks (BOMs) and converts CRLF and lone CR line endings in `documents/trunk` documentation, frontend and build text inputs to LF in place, so these encoding and line-ending differences do not change asset hashes across platforms. It writes only files that need conversion and skips frozen release directories, dependencies, generated directories and binary assets.

Stage the intended inputs before committing. The `gh-pages` pre-commit hook builds the site and includes generated outputs in the same commit; build failures or unstaged/untracked build inputs stop the commit. Configure the hook in each clone.

After review, push `gh-pages` and set GitHub Pages to **Deploy from a branch → gh-pages → /(root)**. No custom build workflow is needed. GitHub's web editor does not run local hooks, so build and commit changes locally before publishing.

## Content and routes

- [`versions.json`](versions.json) lists `trunk` and the available major.minor release snapshots stored under `documents/<version>`. Release versions are shown in descending numeric order, with `trunk (development)` always last. The default is the latest release, or trunk if no release exists. Each version directory contains `docs/en_GB`, `docs/zh_CN`, shared About/notices Markdown, `images-raw` and generated `images`; the build generates its HTML entry, per-version `manifest.json` and language search indexes.
- Each language's root `order.json` defines the `home` Markdown entry, the `faq` tree root and ordered `sections`. FAQ uses `{"key":"faq","path":"FAQ"}`; its directory's `order.json` defines the scenario pages in an ordered `items` tree, using keys such as `faq/projects`. Each top-level chapter also has an `order.json` with an ordered `items` tree. Nodes have a stable `key`, a `path` relative to their parent directory, and `children` for folders in the tree.
- Each version and language owns its own `docs/<language>/FAQ/` scenario pages. FAQ content is not shared across versions; its links point to the documentation in the same version and language.
- Use array order for navigation; filenames need no ordering prefixes. Preserve keys when renaming or reordering, and use the same keys for matching English and Chinese content so existing `doc` links stay valid.

| Route or parameter | Purpose |
| --- | --- |
| `/Ludork/docs/trunk/` | Development documentation; `lang`, `doc`, `path` and heading fragments select content. `path` is relative to the version directory. |
| `/Ludork/docs/v1.0/` | The frozen `1.0` documentation, available after creating that snapshot. The same content parameters apply. |
| `/Ludork/docs/trunk/?lang=en_GB&doc=faq/projects` | The selected version's Projects and Upgrades FAQ page; FAQ scenario keys select individual pages. |
| `/Ludork/`, `/Ludork/about/`, `/Ludork/notices/`, `/Ludork/credits/` | Website entries; About and notices accept `version=trunk` or a release such as `version=1.0`, defaulting to the latest release or, if none exists, trunk. |
| `embedded=1` | Hides the website header and the About/notices/credits footer; language and version navigation preserve it. |

The editor supplies its language when opening embedded pages. Development editors select trunk; release editors select the snapshot matching their major.minor version.

The documentation sidebar provides a Documentation link and an expandable FAQ node with scenario pages. Below the version selector, full-text search (`Ctrl+K` / `⌘K`) queries the selected version and language's generated search index across the home page, FAQ pages and chapters, while the title filter narrows the chapter tree directly. The former chapter tabs are the chapter tree's first-level nodes.

## Documentation search index

The build generates `/Ludork/docs/trunk/search-index.{language}.json` for development documentation and `/Ludork/docs/v{version}/search-index.{language}.json` for release snapshots, using this schema:

```text
{ version, language, documents: [{ key, title, path, content }] }
```

`version` is `"trunk"` for development documentation or the snapshot's major.minor value for a release. The index includes the home page, all FAQ scenario pages and all chapter documents in navigation order. `title` is the filename without `.md`, `path` is relative to the version directory, and `content` is the full Markdown with LF line endings. Select the required version and language explicitly. The index becomes available online after publishing and is independent of the sidebar's title filter.
