# PowerDarwin

A guide for coding agents working in this repo. What the project is and its rules are in [README.md](README.md), and what the system does and how it is built, part by part, in the book, in [docs/src/](docs/src/).

## Read first

- [README.md](README.md): what the project is, the rules every change follows, and how to build and install it.
- [DEVIATIONS.md](DEVIATIONS.md): every change from Apple's sources and build, one row each.
- [hardware/](hardware/): the machines tested, and the drivers each one needs.
- The book in [docs/src/](docs/src/): the method, and for each part of the system what works, how it is built, what differs from Apple's and how it is proved.
- [RESOURCES.md](RESOURCES.md): other people's work, tools, and where Apple's sources and binaries live.

## Machines

- A current Mac fetches the sources and Roots with `scripts/fetch-sources` and `scripts/fetch-roots`, since Leopard cannot reach GitHub or archive.org over TLS. They land in `sources/` and `roots/`, which git ignores, and `manifest/` holds their hashes. `scripts/download-kit` runs both and packs them with the repo into `PowerDarwin-kit.tar`.
- A PowerPC Mac with Leopard, Xcode 3.1.4 and darwinbuild's `Darwin9` branch builds, in the build folder `~/9L30`; an Intel Mac with Leopard, Xcode 3.1.4 and Rosetta, or a Leopard guest under KVM, can build too (D163 to D168). The scripts reach it through the SSH host name given as `<host>`, or run on it with `--here=<build folder>`. `scripts/build-image` runs every step of `manifest/build-order` there from an unpacked kit, and `scripts/install-image` puts the image onto a partition.
- Keep the access details of your own machines in a git-ignored file, such as `CLAUDE.local.md`.

## Making a change

- Follow the README's rules in order: change the build environment first, then take Apple's own fix from another release, and only then write a new patch, as small as possible.
- List every patch, build-environment workaround and replacement in DEVIATIONS.md, with the next free ID, its kind, and the Apple release with the same fix, if any.
- Patches go in `patches/<project>-<version>/`, one file per fix, whose first line gives the deviation, the date of its last change and its licence, as the others do. Build-environment workarounds go in `env/`, each with a step in `scripts/prepare-buildroot`. New code that stands in for a closed Apple part goes in `replacements/`, with its own copy of the licence.
- A new build, or a new `prepare-buildroot` step, goes into `manifest/build-order` where the builds first need it; a `prepare` step that says `waiting` there stops `build-image`.
- Check each image with `scripts/check-image`: only the files that `scripts/make-test-image` writes may come from outside the builds.
- `scripts/build-image` runs every darwinbuild through `scripts/run-darwinbuild`, in UTC and under the host name `powerdarwin.invalid` and the login name `root` (D125); build by hand through it too for any Root that goes into a release.
- A release image is made with `make-test-image --release=<name>` and checked and packed by `scripts/make-release` on the build machine; `scripts/publish-release` uploads it from a current computer, only with `--yes` and the owner's agreement.
- Ask the machine's owner before restoring an image onto a partition or changing what a machine boots.

## On the build machine

- Leopard's sudo has no `/usr/local/bin` in its path: run `sudo /usr/local/bin/darwinbuild <project>` from `~/9L30`.
- Start long builds with `nohup … < /dev/null &` as a command of its own, never inside an `&&` list, then grep the log for `error:` and `BUILD FAILED`.
- Build a project's headers first, with `darwinbuild -headers <project>`, when the build environment holds older ones.
- The `prepare-buildroot` steps that write into the build environment need its sparse bundle attached: `sudo hdiutil attach .build/buildroot.sparsebundle -readwrite -owners on` in `~/9L30`.
- In a chroot of the image on the build machine, never run a `launchctl` command that talks to launchd: the chroot shares the host's launchd.
- Leopard has no `shasum` on its path: use `md5 -r`.

## Page views

- `docs/src/count.js` is an unmodified copy of one of GoatCounter's numbered `count.vN.js` files. The `Update GoatCounter script` workflow opens a pull request with the newest one every month; never edit the file.
- `docs/theme/head.hbs` loads it on every page of the book, points it at the Worker's `/hit` endpoint, and swaps `sendBeacon` for `fetch` on the whole page, because blockers drop third-party beacons; nothing else on the book's pages calls `sendBeacon`. `count.js` does not count pages served from `localhost`.
- The Worker in `worker/` accepts only `POST /hit` from `ALLOWED_ORIGIN`, with a path of at most 512 characters under `ALLOWED_PATH_PREFIX`, and forwards the hit with the visitor's country, user agent and language, never the IP address. GoatCounter cannot group hits by visitor without it, so every page view counts as a visit. A browser set to send no referrer sends `Origin: null`, so its page views are refused and not counted. Cloudflare keeps a log of each request with its URL, whose query holds the page's path, title and referrer (`observability` in `worker/wrangler.jsonc`). `GOATCOUNTER_TOKEN` is a Wrangler secret (`worker/.dev.vars` locally), never committed. Deploying the Worker is a manual `pnpm run deploy` in `worker/`: the Book workflow does not touch it.

## Commits and documents

- Commits follow Conventional Commits (`feat:`, `fix:`, `build:`, `test:`, `docs:`, `chore:`), subject line only, one change each.
- Keep out of git: serial numbers, the platform UUID, volume UUIDs, MAC addresses, `ioreg -l` and `nvram` dumps (git ignores `reference/*/ioreg-l.txt` and `reference/*/nvram.txt`), test passwords (git ignores `images/`), and photo metadata (strip it with `exiftool -all=`).
- Documents have one line per paragraph or list item. The book follows [docs/STYLE.md](docs/STYLE.md).
