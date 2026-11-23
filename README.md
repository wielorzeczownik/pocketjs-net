<h1 align="center">PocketJS net</h1>

<p align="center">
  <a href="https://github.com/wielorzeczownik/pocketjs-net/actions/workflows/release.yml"><img src="https://img.shields.io/github/actions/workflow/status/wielorzeczownik/pocketjs-net/release.yml?branch=main&style=flat-square&label=build&labelColor=2d333b&color=2ea043" alt="Build Status"/></a>
  <a href="https://github.com/wielorzeczownik/pocketjs-net/releases/latest"><img src="https://img.shields.io/github/v/release/wielorzeczownik/pocketjs-net?style=flat-square&labelColor=2d333b&color=2ea043" alt="Latest Release"/></a>
  <a href="https://github.com/wielorzeczownik/pocketjs-net/blob/main/LICENSE"><img src="https://img.shields.io/badge/License-MIT-2ea043?style=flat-square&labelColor=2d333b" alt="License: MIT"/></a>
  <br/>
  <img src="https://img.shields.io/badge/C-A8B9CC?style=flat-square&logo=c&logoColor=white" alt="C"/>
  <img src="https://img.shields.io/badge/TypeScript-3178C6?style=flat-square&logo=typescript&logoColor=white" alt="TypeScript"/>
</p>

HTTPS and HTTP for [PocketJS](https://github.com/pocket-nexus/pocketjs) apps on the PSP, directly over Wi-Fi, without a relay, a PocketJS fork or a `seplugins` plugin. Requires the ARK custom firmware.

The game's `EBOOT.PBP` is a loader that sets up Wi-Fi and TLS (curl and Mbed TLS), then starts the unchanged PocketJS runtime from the same file and serves the app's requests in the background.

## Installation

The package is published to GitHub Packages, which needs a token with `read:packages` even for public packages (`gh auth refresh -s read:packages`). Add to the app's `.npmrc`:

```text
@wielorzeczownik:registry=https://npm.pkg.github.com
//npm.pkg.github.com/:_authToken=${GITHUB_TOKEN}
```

```bash
bun add @wielorzeczownik/pocketjs-net
pocket compile --manifest pocket.app.json --target psp-runtime --output dist/app.pocket
pocket pack --target psp dist/app.pocket --output dist/game.zip \
  --runtime node_modules/@wielorzeczownik/pocketjs-net/runtime/psp
```

Use the `pocket` CLI from the PocketJS release named in the package's peer dependency. Copy the game folder from `dist/game.zip` to `PSP/GAME/<folder>`. The folder name is also the app's data directory, so keep it between updates.

Building from source is described in [CONTRIBUTING.md](CONTRIBUTING.md).

## Usage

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

The default User-Agent is `PocketJS-net/0.1 (PSP-3000; 04g; 6.61) mbedTLS/3.6.7`. `userAgentProduct: 'MyApp/2'` replaces only its first part, and a `User-Agent` header replaces all of it.

Failures reject with a `NetError` whose `code` is one of `unavailable`, `invalid_request`, `dns`, `connect`, `tls`, `timeout`, `redirect`, `response_too_large`, `protocol` or `other`. An HTTP error status is not a failure. The body can be read once.

### Images

```tsx
import { RemoteImage } from '@wielorzeczownik/pocketjs-net/image';

<RemoteImage
  src="https://example.com/cover.jpg"
  fallback={() => <Spinner />}
/>;
```

The loader downloads the image, decodes it, scales it down and writes a texture that the app uploads with `uploadImgEntry`. JPEG, PNG, GIF (the first frame) and WebP (the first frame) are supported. The box takes the picture's size unless `style` sets one, and the texture is freed when `src` changes or the component goes away. A picture not in memory is read or requested only once `src` has stayed for 150 ms, so rows flicked past in a list never touch the Memory Stick. `fetchImage(url, options)` returns the texture itself for apps that manage it, to be freed with `releaseImage`.

| Option      | Default | Limit |
| ----------- | ------- | ----- |
| `maxSide`   | 256     | 512   |
| `pixels`    | `auto`  |       |
| `cache`     | `true`  |       |
| `headers`   |         | 32    |
| `timeoutMs` | 30 s    | 120 s |
| `maxBytes`  | 512 KiB | 1 MiB |

`pixels: 'auto'` gives `rgba8888` to images with transparency and `rgb565`, half the memory, to the rest. Decoded textures are kept in `img/` in the app's data directory and reused for the same URL and options, also after a restart. There is no HTTP revalidation: change the URL or call `clearImageCache()` when an image changes. A texture nobody shows stays in memory for the next user of the same URL and options, up to 4 MiB of such textures (`setImageMemoryBudget(bytes)`), so showing it again skips the Memory Stick. `await preloadImages(urls, options)` behind a loading screen puts textures in memory ahead of time, as baked images are, and returns the URLs that failed. Besides the codes of `fetch`, an image fails with `http` (with `status`) for a status outside 200 to 299 and with `image` for a picture that cannot be decoded.

```ts
import { wifi } from '@wielorzeczownik/pocketjs-net/wifi';

const status = wifi.status();
if (status?.saved.length) wifi.connect(status.saved[0].slot);
```

The loader tries the last working network first, then the others saved in the PSP settings. After `wifi.connect`, only the chosen network is tried; if it fails, the next request falls back to the others.

## Limitations

- ARK only: TLS keys come from the KIRK generator through `kuKernelCall`.
- Up to 3 redirects, followed like `fetch` does: 301, 302 and 303 continue as GET, 307 and 308 repeat the method and body.
- One request at a time.
- Interlaced PNG and CMYK JPEG are not decoded. Images are scaled with the nearest pixel, after JPEG's own scaling by up to 8.
- Requests briefly sit on the Memory Stick as plain files.
- Text can use only the glyphs baked into the app.
- No network in PPSSPP, which has no KIRK. For testing, `make app-emulator PROJECT="$PWD"` builds a copy with weak, predictable keys and runs it in PPSSPP. Never use that build on a console or for real secrets.

## Acknowledgements

This project stands on other people's work:

- [pspdev](https://github.com/pspdev): the toolchain and PSPSDK, including the KIRK command numbers from `pspcrypt.h`, `kubridge.h` and the NID libraries.
- [ARK-4](https://github.com/PSP-Archive/ARK-4) and [ARK-5](https://github.com/PSP-Arkfive/ARK-5): custom firmware with `kuKernelCall` and `sctrlHENFindFunction`, which make KIRK reachable from user mode. The FTP server used for testing is probably `PSPFTP.PRX` from the ARK folder on the card.
- [PocketJS](https://github.com/pocket-nexus/pocketjs), MIT: the runtime, the framework and `pocket pack`, used here unchanged, and the `net` and [`system.wifi`](https://github.com/pocket-nexus/pocketjs/blob/main/contracts/spec/wifi.ts) contracts the SDK is modelled on.
- [curl](https://curl.se): the entire HTTP layer.
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls): TLS 1.2 and 1.3.
- [zlib](https://zlib.net) and [cJSON](https://github.com/DaveGamble/cJSON).
- [libjpeg-turbo](https://libjpeg-turbo.org) (based in part on the work of the Independent JPEG Group), [libpng](http://www.libpng.org/pub/png/libpng.html), [giflib](https://giflib.sourceforge.net) and [libwebp](https://chromium.googlesource.com/webm/libwebp): image decoding.
- [Mozilla CA](https://wiki.mozilla.org/CA), in PEM form from [curl.se](https://curl.se/docs/caextract.html): the root certificates.
- [Conan](https://conan.io) and [Conan Center](https://conan.io/center): dependency builds and the mbedTLS, zlib, cJSON, libjpeg-turbo, libpng, giflib and libwebp recipes.
- [PPSSPP](https://www.ppsspp.org/): the emulator used for testing.
- [badssl.com](https://badssl.com/) and [httpbin.org](https://httpbin.org/): test servers.
- SilverSpring: [notes on the KIRK commands](https://uofw.github.io/upspd/docs/SilverSpring_Blog/my.malloc.us/silverspring/2008/08/sborps-random-fact-04/index.html), including the PRNG, archived by [uOFW](https://github.com/uofw/uofw).
