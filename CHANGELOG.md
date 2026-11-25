# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [2.0.0](https://github.com/wielorzeczownik/pocketjs-net/compare/v1.3.0...v2.0.0) - 2026-11-25

### Breaking Changes

- Build apps as .pkb bundles on PocketJS 0.17 (#39) ([260810b](https://github.com/wielorzeczownik/pocketjs-net/commit/260810b37f7d4615d05aee279e8c4ed3175cbbbb))

### Dependencies

- Lock file maintenance (#31) ([cc6f088](https://github.com/wielorzeczownik/pocketjs-net/commit/cc6f0888448bfd31351f3dd2c3a65738838e9175))

## [1.3.0](https://github.com/wielorzeczownik/pocketjs-net/compare/v1.2.0...v1.3.0) - 2026-11-24

### Features

- Detect PPSSPP at runtime instead of building a separate emulator copy (#33) ([02c2df9](https://github.com/wielorzeczownik/pocketjs-net/commit/02c2df9bdf8075ac3c42d73698e4deb3e68564ee))

### Documentation

- Load the logo from a relative path so it shows in a private repo (#38) ([dc5e19b](https://github.com/wielorzeczownik/pocketjs-net/commit/dc5e19b4cbc99a77645e168a4f5f7bc693488539))
- Drop the pointer to contributing (#36) ([26c9a70](https://github.com/wielorzeczownik/pocketjs-net/commit/26c9a705146334965904658eaaec0577039a614b))
- Rewrite readme, contributing and security (#35) ([741abf4](https://github.com/wielorzeczownik/pocketjs-net/commit/741abf48b784fbbf3fa2761ab5da508e3836befa))

### Build System

- Drop the baseUrl that the PocketJS tsconfig already sets (#37) ([587c7ce](https://github.com/wielorzeczownik/pocketjs-net/commit/587c7ce4f2bab60a6527a868cde39fbb0acc20ba))
- Move the C build to CMake (#34) ([8fa8b9b](https://github.com/wielorzeczownik/pocketjs-net/commit/8fa8b9b95b49cd4f3583535bb2803273384699ca))

### CI/CD

- Update taiki-e/install-action action to v2.90.5 (#28) ([09b03de](https://github.com/wielorzeczownik/pocketjs-net/commit/09b03deed996b97910bd249cb274408add2b236c))
- Update dependency llvm/llvm-project to v23.1.6 (#27) ([2f4fbe9](https://github.com/wielorzeczownik/pocketjs-net/commit/2f4fbe9f475a5d42a4afff905afd488733669e1c))
- Update dependency astral-sh/uv to v0.13.9 (#26) ([0153415](https://github.com/wielorzeczownik/pocketjs-net/commit/015341587dbba4ca657d0c730698f386a9b8cbd6))

### Dependencies

- Update dependency typescript-eslint to v8.73.0 (#30) ([ca8e283](https://github.com/wielorzeczownik/pocketjs-net/commit/ca8e283e35404af6f7226916675b878fdd66f32d))
- Update dependency eslint to v10.15.0 (#29) ([fbeae97](https://github.com/wielorzeczownik/pocketjs-net/commit/fbeae97471a7fde37cf846a047fd5cd3fecf9d91))
- Update dependency vitest to v5.1.1 (#25) ([cf91f04](https://github.com/wielorzeczownik/pocketjs-net/commit/cf91f046d6443ff285d1e6f338398c7ac3470cb3))

## [1.2.0](https://github.com/wielorzeczownik/pocketjs-net/compare/v1.1.2...v1.2.0) - 2026-11-23

### Features

- Preload images and read cached textures in one card read (#32) ([b583adf](https://github.com/wielorzeczownik/pocketjs-net/commit/b583adf52232e5787d32ff62452a83b887bb1879))

### Dependencies

- Update dependency solid-js to v1.9.20 (#24) ([cb3bc9b](https://github.com/wielorzeczownik/pocketjs-net/commit/cb3bc9b6a2e89a89e74a838fe0950d6e888cf218))
- Update dependency ruff to v0.17.6 (#23) ([c46124f](https://github.com/wielorzeczownik/pocketjs-net/commit/c46124f4f144d3e83177e8da9c26906734e6a61c))

## [1.1.2](https://github.com/wielorzeczownik/pocketjs-net/compare/v1.1.1...v1.1.2) - 2026-11-16

### CI/CD

- Update dependency astral-sh/uv to v0.13.8 (#18) ([ab1a343](https://github.com/wielorzeczownik/pocketjs-net/commit/ab1a3434737001fa34ae57ed34763d94b0952a1f))
- Update softprops/action-gh-release action to v3.0.4 (#19) ([4bd75f0](https://github.com/wielorzeczownik/pocketjs-net/commit/4bd75f0d3964965cfdb8a3cbc69e669e63742416))
- Update dependency prettier to v3.10.1 (#20) ([8aa2da3](https://github.com/wielorzeczownik/pocketjs-net/commit/8aa2da3d1defb5795bdd8103cddbc460a9fee3b7))
- Update taiki-e/install-action action to v2.90.3 (#21) ([35aa7c4](https://github.com/wielorzeczownik/pocketjs-net/commit/35aa7c4accd5a96ba13412433fd921e266fb9531))

### Dependencies

- Lock file maintenance (#22) ([a0a9267](https://github.com/wielorzeczownik/pocketjs-net/commit/a0a92671e2b41ea0b872f8805503a7abfd69033e))
- Update dependency solid-js to v1.9.19 (#16) ([a08f16e](https://github.com/wielorzeczownik/pocketjs-net/commit/a08f16e797badcf21dbee51437553d767b4c6c05))
- Update dependency vite to v8.3.8 (#17) ([96922a8](https://github.com/wielorzeczownik/pocketjs-net/commit/96922a8cf0ea90ef61794d285c5208f6b597775e))
- Update dependency ruff to v0.17.5 (#15) ([a3dd656](https://github.com/wielorzeczownik/pocketjs-net/commit/a3dd656083f2690f8d8a75ef7d858475242c670b))

## [1.1.1](https://github.com/wielorzeczownik/pocketjs-net/compare/v1.1.0...v1.1.1) - 2026-11-14

### Bug Fixes

- Keep wifi.status() from throwing while the loader swaps its file (#13) ([6417c3a](https://github.com/wielorzeczownik/pocketjs-net/commit/6417c3ab8d7d89decd80f2791bed8a5b852e6745))

### Performance

- Keep card reads and requests out of the frame loop and run the mailbox thread below every PocketJS thread (#14) ([9175d05](https://github.com/wielorzeczownik/pocketjs-net/commit/9175d058993e134d9e094d048e69a023b075822d))

### CI/CD

- Retry apt downloads on transient network failures (#12) ([c9290ea](https://github.com/wielorzeczownik/pocketjs-net/commit/c9290eacadda241961adfa28a9e210e7c675df95))

## [1.1.0](https://github.com/wielorzeczownik/pocketjs-net/compare/v1.0.1...v1.1.0) - 2026-11-11

### Features

- Keep released textures in memory for reuse (#11) ([ce6c12c](https://github.com/wielorzeczownik/pocketjs-net/commit/ce6c12ccdb15f4c74a7ef408054ce5a7c03adca0))

### Bug Fixes

- Load the runtime by path on real hardware (#10) ([d0429b3](https://github.com/wielorzeczownik/pocketjs-net/commit/d0429b300c35d0801aedd717ff370ad5ce45f476))

## [1.0.1](https://github.com/wielorzeczownik/pocketjs-net/compare/v1.0.0...v1.0.1) - 2026-11-11

### Bug Fixes

- Drop trailing slash from cache directory (#9) ([115edd4](https://github.com/wielorzeczownik/pocketjs-net/commit/115edd44a10d2520ab9e4c5ee6b5b351a782fc11))

## [1.0.0](https://github.com/wielorzeczownik/pocketjs-net/compare/v0.1.0...v1.0.0) - 2026-11-10

### Breaking Changes

- Let a User-Agent header replace the whole string (#8) ([b2fb83d](https://github.com/wielorzeczownik/pocketjs-net/commit/b2fb83da7a1d1208d85b73779da753faad475744))

### Features

- Load images from URLs as textures (#7) ([734d011](https://github.com/wielorzeczownik/pocketjs-net/commit/734d0113e87f404507061e118d2125099db86cda))

### Build System

- Drop engines field from package.json ([ed88a56](https://github.com/wielorzeczownik/pocketjs-net/commit/ed88a564ae5f2fa026b5743e9dd7bcecadd50d9b))
- Run markdownlint standalone ([32cb08b](https://github.com/wielorzeczownik/pocketjs-net/commit/32cb08becc72ded741870529bc5402150ec504db))

### CI/CD

- Update dependency node to v26 (#5) ([1f6a353](https://github.com/wielorzeczownik/pocketjs-net/commit/1f6a353bcca331ef21e5340fb40e19fdc5b3eb27))
- Update taiki-e/install-action action to v2.89.1 (#2) ([625ac34](https://github.com/wielorzeczownik/pocketjs-net/commit/625ac34b81070b0a8e16d64ea4f6780e00da8513))
- Download LLVM from official releases ([bab76d7](https://github.com/wielorzeczownik/pocketjs-net/commit/bab76d72640dc6fd267be6bb3aad83fe26c0d8e5))

### Dependencies

- Lock file maintenance (#6) ([c106925](https://github.com/wielorzeczownik/pocketjs-net/commit/c10692516c6c6d8ca56331c2a5a08881eaa85280))
- Update dependency mypy to v2.4.1 (#1) ([6495ffc](https://github.com/wielorzeczownik/pocketjs-net/commit/6495ffcd1ca4955831c275caf967ae52ccb2fb38))
- Update dependency typescript to v6 (#3) ([793c6bb](https://github.com/wielorzeczownik/pocketjs-net/commit/793c6bb3236a01be4d413d3be877e7f349cfb689))

## [0.1.0] - 2026-11-10

### Features

- Initial release of pocketjs-net ([d5b4da1](https://github.com/wielorzeczownik/pocketjs-net/commit/d5b4da1cff9c0ccad724e6e5a3445f4c701fdca4))

### CI/CD

- Point the CLI at the cloned framework ([60e9afc](https://github.com/wielorzeczownik/pocketjs-net/commit/60e9afc059a4631e7f52d14ac1d19cfeb4401d75))
- Pass token to git-cliff for private repo ([d503bff](https://github.com/wielorzeczownik/pocketjs-net/commit/d503bff881814b66beaf5aeb8d9aa2febd0d7f62))

