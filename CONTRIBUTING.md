# Contributing

Every contribution helps, including a typo fix, a bug report, or a question about how something works. For anything bigger than a small fix, opening an issue first is a good idea, so we can agree on the approach before you spend time on it.

## Setup

You need [pspdev](https://github.com/pspdev/pspdev), [Bun](https://bun.sh), Node, [uv](https://docs.astral.sh/uv/), CMake, LLVM and [markdownlint-cli2](https://github.com/DavidAnson/markdownlint-cli2) (`brew install cmake llvm uv markdownlint-cli2` on macOS). PPSSPP is optional.

```bash
git clone https://github.com/wielorzeczownik/pocketjs-net.git
cd pocketjs-net
make pocketjs   # PocketJS at the release CI uses, in .pocketjs
uv sync
npm ci
make setup      # links PocketJS into node_modules
make deps       # C dependencies with Conan
```

`npm ci` and `npm install` break the PocketJS links, so run `make pocketjs` and `make setup` after them. `POCKETJS`, `PSPDEV`, `LLVM` and `PPSSPP` point `make` at your own copies.

## Checks

CI runs these on every pull request. You don't have to run them all locally, since CI will point out anything that's off:

```bash
make check   # format-check, lint, test, analyze, build, typecheck, typecheck-python
shfmt --diff scripts/
shellcheck scripts/*.sh
actionlint
```

`make format` and `npm run fix` fix what they can on their own.

## Testing on a PSP

CI and PPSSPP can't show everything, so changes to the loader, TLS or Wi-Fi need a run on a real PSP. `make console-tests` builds the tests into `dist/console-tests`. Copy that folder to `PSP/GAME/TEST`, and the log goes to `ms0:/mbed.log`. `make emulator` runs the same tests in PPSSPP.

The loader depends on details of the PocketJS runtime that aren't an official contract (the program path in the start argument, 2 MB free at startup, the data directory), so check it after every PocketJS update.

## Code style

- Names have at least 3 characters and aren't abbreviations.
- A comment is one short line that explains why, where the code can't say it.
- A disabled lint rule carries the reason next to it.

## Commits and pull requests

Commits follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat(sdk): ...`, `fix(loader): ...`), because the changelog and version bumps are generated from them. The scope names the area, e.g. `core`, `loader`, `sdk`, `wifi`, `deps`. Don't worry if you get it wrong, it can be fixed before merging.

Smaller PRs that do one thing are easier to review. If you can't test something on a PSP, open the PR anyway and say so, and we'll work it out together.

Bugs and ideas go to [issues](https://github.com/wielorzeczownik/pocketjs-net/issues). Security problems go through [SECURITY.md](SECURITY.md).

Contributions are licensed under the [MIT License](LICENSE).
