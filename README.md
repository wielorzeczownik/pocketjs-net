<p align="center"><img src="assets/logo.svg" alt="PocketJS Net logo" height="200"/></p>

<h1 align="center">PocketJS Net</h1>

<p align="center">
  <a href="https://github.com/wielorzeczownik/pocketjs-net/actions/workflows/release.yml"><picture><source media="(prefers-color-scheme: dark)" srcset="https://img.shields.io/github/actions/workflow/status/wielorzeczownik/pocketjs-net/release.yml?branch=main&style=flat-square&labelColor=2d333b&color=3fb950"/><source media="(prefers-color-scheme: light)" srcset="https://img.shields.io/github/actions/workflow/status/wielorzeczownik/pocketjs-net/release.yml?branch=main&style=flat-square&color=2ea043"/><img src="https://img.shields.io/github/actions/workflow/status/wielorzeczownik/pocketjs-net/release.yml?branch=main&style=flat-square&labelColor=2d333b&color=3fb950" alt="Release"/></picture></a> <a href="https://github.com/wielorzeczownik/pocketjs-net/releases/latest"><picture><source media="(prefers-color-scheme: dark)" srcset="https://img.shields.io/github/v/release/wielorzeczownik/pocketjs-net?style=flat-square&labelColor=2d333b&color=3fb950"/><source media="(prefers-color-scheme: light)" srcset="https://img.shields.io/github/v/release/wielorzeczownik/pocketjs-net?style=flat-square&color=2ea043"/><img src="https://img.shields.io/github/v/release/wielorzeczownik/pocketjs-net?style=flat-square&labelColor=2d333b&color=3fb950" alt="Latest Release"/></picture></a> <a href="https://www.npmjs.com/package/@wielorzeczownik/pocketjs-net"><picture><source media="(prefers-color-scheme: dark)" srcset="https://img.shields.io/npm/v/%40wielorzeczownik%2Fpocketjs-net?style=flat-square&labelColor=2d333b&color=3fb950"/><source media="(prefers-color-scheme: light)" srcset="https://img.shields.io/npm/v/%40wielorzeczownik%2Fpocketjs-net?style=flat-square&color=2ea043"/><img src="https://img.shields.io/npm/v/%40wielorzeczownik%2Fpocketjs-net?style=flat-square&labelColor=2d333b&color=3fb950" alt="npm"/></picture></a> <a href="https://github.com/wielorzeczownik/pocketjs-net/blob/main/LICENSE"><picture><source media="(prefers-color-scheme: dark)" srcset="https://img.shields.io/badge/License-MIT-3fb950?style=flat-square&labelColor=2d333b"/><source media="(prefers-color-scheme: light)" srcset="https://img.shields.io/badge/License-MIT-2ea043?style=flat-square"/><img src="https://img.shields.io/badge/License-MIT-3fb950?style=flat-square&labelColor=2d333b" alt="License: MIT"/></picture></a>
  <br/>
  <a href="https://en.cppreference.com/w/c"><img src="https://img.shields.io/badge/C-A8B9CC?style=flat-square&logo=c&logoColor=white" alt="C"/></a> <a href="https://www.typescriptlang.org"><img src="https://img.shields.io/badge/TypeScript-3178C6?style=flat-square&logo=typescript&logoColor=white" alt="TypeScript"/></a> <a href="https://en.wikipedia.org/wiki/PlayStation_Portable"><img src="https://img.shields.io/badge/PSP-003791?style=flat-square&logo=playstation&logoColor=white" alt="PSP"/></a>
</p>

HTTPS and HTTP for [PocketJS](https://github.com/pocket-nexus/pocketjs) apps on the PSP. Requests go straight over Wi-Fi, with no relay server, no PocketJS fork and no `seplugins` plugin. It needs the ARK custom firmware.

The game's `EBOOT.PBP` is a small loader. It connects to Wi-Fi, sets up TLS with curl and Mbed TLS, starts the unchanged PocketJS runtime packed into the same file, and serves the app's requests in the background.

## Installation

Install the package, then pack the app with its runtime instead of the default one:

```bash
bun add @wielorzeczownik/pocketjs-net
pocket compile --target psp-runtime --output dist/app.pkb
pocket pack --target psp --bundle dist/app.pkb --output dist/game.zip \
  --runtime node_modules/@wielorzeczownik/pocketjs-net/runtime/psp
```

Use the `pocket` CLI from the PocketJS release named in the package's peer dependency. Copy the game folder from `dist/game.zip` to `PSP/GAME/<folder>` on the card. The folder name is also the app's data directory, so keep it the same between updates.

## Requests

```ts
import { fetch } from '@wielorzeczownik/pocketjs-net/net';

const response = await fetch('https://example.com/data.json', {
  timeoutMs: 15_000,
});
if (response.ok) show(response.json());
```

| Option      | Default | Limit   |
| ----------- | ------- | ------- |
| `method`    | `GET`   |         |
| `headers`   |         | 32      |
| `body`      |         | 64 KiB  |
| `timeoutMs` | 30 s    | 120 s   |
| `maxBytes`  | 128 KiB | 256 KiB |

The default User-Agent looks like `PocketJS-net/1.2 (PSP-3000; 04g; 6.61) mbedTLS/3.6.7`, with the console model, generation and firmware filled in. `userAgentProduct: 'MyApp/2'` replaces only its first part, and a `User-Agent` header replaces all of it.

A failed request rejects with a `NetError`. Its `code` is one of `unavailable`, `invalid_request`, `dns`, `connect`, `tls`, `timeout`, `redirect`, `response_too_large`, `protocol` or `other`. An HTTP error status is a normal response, not a failure. The body can be read once.

## Images

```tsx
import { RemoteImage } from '@wielorzeczownik/pocketjs-net/image';

<RemoteImage
  src="https://example.com/cover.jpg"
  fallback={() => <Spinner />}
/>;
```

The loader downloads the image, decodes it, scales it down and writes a texture that the app uploads with `uploadImgEntry`. It reads JPEG, PNG, GIF and WebP, and takes the first frame of an animation.

| Option      | Default | Limit |
| ----------- | ------- | ----- |
| `maxSide`   | 256     | 512   |
| `pixels`    | `auto`  |       |
| `cache`     | `true`  |       |
| `headers`   |         | 32    |
| `timeoutMs` | 30 s    | 120 s |
| `maxBytes`  | 512 KiB | 1 MiB |

- **Size.** The box takes the picture's size unless `style` sets one.
- **Pixels.** `pixels: 'auto'` gives `rgba8888` to images with transparency and `rgb565` to the rest, which takes half the memory.
- **Lists.** A picture that isn't in memory is loaded only once `src` has stayed the same for 150 ms, so rows flicked past never touch the Memory Stick.
- **Disk cache.** Textures are kept in `img/` in the app's data directory and reused for the same URL and options, also after a restart. There is no HTTP revalidation, so change the URL or call `clearImageCache()` when an image changes.
- **Memory.** A texture is freed when `src` changes or the component goes away, but stays in memory for the next user of the same URL and options, up to 4 MiB in total. `setImageMemoryBudget(bytes)` changes the limit.
- **Preloading.** `await preloadImages(urls, options)` behind a loading screen puts textures in memory ahead of time and returns the URLs that failed.
- **Manual use.** `fetchImage(url, options)` returns the texture itself, to be freed with `releaseImage`.

Besides the `fetch` codes, an image can fail with `http` (with a `status`) for a status outside 200 to 299, and with `image` for a picture that can't be decoded.

## Wi-Fi

```ts
import { wifi } from '@wielorzeczownik/pocketjs-net/wifi';

const status = wifi.status();
if (status?.saved.length) wifi.connect(status.saved[0].slot);
```

The loader tries the last network that worked, then the others saved in the PSP settings. After `wifi.connect`, it tries only the chosen network. If that fails, the next request falls back to the others.

## Limitations

- Only ARK works, because TLS keys come from the KIRK generator through `kuKernelCall`.
- One request at a time.
- Up to 3 redirects, handled like in `fetch`: 301, 302 and 303 continue as GET, while 307 and 308 repeat the method and body.
- Interlaced PNG and CMYK JPEG aren't decoded. Images are scaled by nearest pixel, after JPEG's own scaling by up to 8.
- Requests and responses briefly sit on the Memory Stick as plain files.
- Text can use only the glyphs baked into the app.
- PPSSPP has no KIRK, so the keys there are weak and predictable. Don't send real secrets from the emulator. `make app-emulator PROJECT="$PWD"` runs the app in PPSSPP.

## Acknowledgements

This project builds on knowledge shared by:

- [pspdev](https://github.com/pspdev): the KIRK command numbers in `pspcrypt.h`, `kubridge.h` and the NID libraries.
- [ARK-4](https://github.com/PSP-Archive/ARK-4) and [ARK-5](https://github.com/PSP-Arkfive/ARK-5): `kuKernelCall` and `sctrlHENFindFunction`, which make KIRK reachable from user mode.
- SilverSpring: [notes on the KIRK commands](https://uofw.github.io/upspd/docs/SilverSpring_Blog/my.malloc.us/silverspring/2008/08/sborps-random-fact-04/index.html), including the PRNG, archived by [uOFW](https://github.com/uofw/uofw).
- [PPSSPP](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceIo.cpp): the `kemulator:` device used to tell the emulator from a console.
- [PocketJS](https://github.com/pocket-nexus/pocketjs): the `net` and [`system.wifi`](https://github.com/pocket-nexus/pocketjs/blob/main/contracts/spec/wifi.ts) contracts the SDK is modelled on.

The libraries and the root certificates are listed with their licenses in [THIRD_PARTY_LICENSES](THIRD_PARTY_LICENSES). This software is based in part on the work of the Independent JPEG Group.
