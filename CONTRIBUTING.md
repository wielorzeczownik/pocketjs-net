# Contributing to pocketjs-net

Thank you for considering a contribution. This document covers everything you need to get started.

## Overview

HTTPS and HTTP for PocketJS apps on the PSP. The game's `EBOOT.PBP` is a loader: it sets up Wi-Fi and TLS (curl and Mbed TLS), starts the unchanged PocketJS runtime embedded in its own `DATA.PSAR` section, and then serves the requests the app leaves as files in `ms0:/PSP/SAVEDATA/POCKETJS/<game folder>/net/`.

The loader relies on behavior of the generic PocketJS runtime that is not an official contract: the program path in the start argument, 2 MB left free at startup and the data directory above. Check these after every PocketJS update.

## Project structure

```text
.
├── core/              Wi-Fi, HTTPS over curl, KIRK randomness, clock, console model, request parser, image decoding
├── loader/            the EBOOT and the mailbox that serves requests
├── sdk/               fetch, images and wifi for TypeScript apps
├── tests/
│   ├── unit/          C tests on the host with Unity, ASan and UBSan
│   ├── sdk/           SDK tests with Vitest
│   └── console/       tests on a PSP or in PPSSPP: TLS, certificates, redirects, limits
├── CMakeLists.txt     C build: the loader and console tests for the PSP, unit tests on the host
├── Makefile           entry point for every task: dependencies, checks, packaging, PPSSPP
├── conan/
│   ├── profiles/psp   Conan profile for the PSP
│   ├── cmake/         CMake fixes for recipes that assume a hosted platform
│   ├── recipes/       our libcurl and ca-certificates recipes
│   └── host/          dependencies of the host tests
└── scripts/
    ├── bump-version.sh     determines and applies the next release version from git-cliff output
    └── stamp-runtime.mjs   records the loader's checksum in runtime.json for pocket pack
```

## Development setup

Install [pspdev](https://github.com/pspdev/pspdev), [Bun](https://bun.sh), Node, [uv](https://docs.astral.sh/uv/), CMake, LLVM and [markdownlint-cli2](https://github.com/DavidAnson/markdownlint-cli2) (`brew install cmake llvm uv markdownlint-cli2` on macOS). PPSSPP is optional.

```bash
git clone https://github.com/wielorzeczownik/pocketjs-net.git
cd pocketjs-net
make pocketjs   # clones PocketJS into .pocketjs at the release CI uses
uv sync      # Conan, Ruff and mypy at the locked versions
npm ci
make setup   # npm ci removes the links to PocketJS, so run it after
make deps
```

Run `make pocketjs` again after a PocketJS update to keep local builds on the release CI uses. An existing PocketJS clone can be used with `POCKETJS=<path>`, and pspdev with `PSPDEV=<path>`.

| Make variable | Default                                     | Description                                      |
| ------------- | ------------------------------------------- | ------------------------------------------------ |
| `POCKETJS`    | `.pocketjs` in this folder                  | PocketJS clone                                   |
| `PSPDEV`      | from `psp-config`, else `$HOME/pspdev`      | pspdev toolchain                                 |
| `LLVM`        | Homebrew LLVM, else `PATH`                  | LLVM prefix with `clang-format` and `clang-tidy` |
| `PPSSPP`      | `PPSSPPSDL` from `PATH`, else the macOS app | emulator for `make emulator`                     |

To build an app against this checkout instead of the published package, run `make app-setup PROJECT=<app folder>` and `make app-build PROJECT=<app folder>`.

CMake builds in `build/psp` and `build/host`. `make configure` sets up both, and each writes a `compile_commands.json` that editors use to find headers such as `kubridge.h`. Run it again after `make deps`.

## Running checks locally

`make check` runs everything below. CI runs the same commands.

```bash
make format-check   # clang-format, Ruff, Prettier
make lint           # clang-tidy, Ruff, ESLint, markdownlint
make test           # Unity tests with ASan and UBSan, SDK tests with Vitest
make analyze        # psp-gcc -fanalyzer
make build          # PSP builds with -Werror
make typecheck      # TypeScript
make typecheck-python  # mypy on the Conan recipes

shfmt --diff scripts/
shellcheck scripts/*.sh
actionlint
```

To apply autofixable findings instead of just checking: `make format` and `npm run fix`.

## Testing on a PSP and in PPSSPP

- `make console-tests` builds the console tests into `dist/console-tests`. Copy it to `PSP/GAME/TEST`, the log goes to `ms0:/mbed.log`.
- `make emulator` runs the same tests in PPSSPP and prints the log.
- `make app-emulator PROJECT=<app folder>` builds an app and runs it in PPSSPP.
- On a console, the loader writes `PSP/SAVEDATA/POCKETJS/<game folder>/net.log`, recreated at every start.

PPSSPP has no KIRK. The same build detects PPSSPP through its `kemulator:` device and only there falls back to weak, predictable randomness. A console never answers `kemulator:`, so it always uses KIRK and fails closed without it.

## Code style

- Names have at least 3 characters and are not abbreviations, in C, TypeScript and Python alike.
- A comment is one short English line that explains why, where the code cannot say it.
- A disabled lint rule carries the reason next to it.
- Tests live in `tests/`.

## Commit style

This project uses [Conventional Commits](https://www.conventionalcommits.org/). Commit messages drive automatic changelog generation and version bumping.

| Prefix      | When to use                                |
| ----------- | ------------------------------------------ |
| `feat:`     | New feature or behavior                    |
| `fix:`      | Bug fix                                    |
| `perf:`     | Performance improvement                    |
| `refactor:` | Code change without behavior change        |
| `test:`     | Tests only                                 |
| `docs:`     | Documentation only                         |
| `style:`    | Formatting, no logic change                |
| `build:`    | Build tooling and development dependencies |
| `ci:`       | Workflows and CI configuration             |
| `chore:`    | Maintenance that fits nothing above        |

Scope names the area, not the file: `core`, `loader`, `sdk`, `wifi`, `release`, `deps`.

Breaking changes must include `BREAKING CHANGE:` in the commit footer.

## Pull requests

- Keep PRs focused on a single concern.
- Reference any related issue in the PR description.
- Changes to the loader, TLS or Wi-Fi need a run on a real PSP, because CI and PPSSPP cannot show them.
- All CI checks must pass before merging.

## Reporting bugs

Open an [issue](https://github.com/wielorzeczownik/pocketjs-net/issues) and include:

- What you did
- What you expected
- What actually happened
- Console model, firmware and ARK version
- Library version
- The `net.log` from the game's data directory

> For security issues, read [SECURITY.md](SECURITY.md) before opening a public issue.

## License

By contributing you agree that your changes will be licensed under the [MIT License](LICENSE).
