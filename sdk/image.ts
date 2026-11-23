import { after } from '@pocketjs/framework/clock';
import { file, mkdirSync, renameSync, rmSync } from '@pocketjs/framework/fs';
import { getOps } from '@pocketjs/framework/host';
import {
  ResourceImage,
  type ResourceImageProps,
  type TextureResource,
} from '@pocketjs/framework/resource';
import {
  createResourceSlot,
  type ResourceState,
} from '@pocketjs/framework/resource-state';
import {
  createEffect,
  createSignal,
  type JSX,
  onCleanup,
  untrack,
} from 'solid-js';

import {
  type FetchOptions,
  NetError,
  outputPath,
  send,
  type WireImageRequest,
} from './net';

// No trailing slash: the PSP runtime refuses paths with an empty segment.
const CACHE_DIRECTORY = 'img';
const DEFAULT_MAX_SIDE = 256;
const MAX_SIDE = 512;
const ACCEPTED_TYPES = 'image/jpeg,image/png,image/gif,image/webp';
const PSM_BY_PIXELS = { rgb565: 0, rgba8888: 3 } as const;
const HEADER_BYTES = 8;
const TRAILER_BYTES = 4;
const BYTES_PER_PIXEL = 2;
const BYTES_PER_PIXEL_WITH_ALPHA = 4;
const FNV_PRIME = 16_777_619;
const FNV_SEEDS = [2_166_136_261, 3_735_928_559] as const;
const DEFAULT_MEMORY_BUDGET = 4 * 1024 * 1024;
// How long a RemoteImage's src has to stay before a picture not in memory is read or requested. Reading the card
// and writing a request each hold the frame for tens of ms on a PSP, rows flicked past in a list skip both.
const SETTLE_SECONDS = 0.15;
const nothing = (): void => {};

/**
Options of `fetchImage` and `RemoteImage`.
*/
export interface ImageOptions extends Pick<
  FetchOptions,
  'headers' | 'userAgentProduct' | 'timeoutMs' | 'maxBytes'
> {
  /**
  The longer side is scaled down to this. Defaults to 256, capped at 512.
  */
  maxSide?: number;
  /**
  Texture format. `auto`, the default, picks `rgba8888` for images with transparency and `rgb565` for the rest.
  */
  pixels?: 'auto' | 'rgb565' | 'rgba8888';
  /**
  Keeps the decoded texture on the Memory Stick and reuses it for the same URL and options. Defaults to true.
  */
  cache?: boolean;
}

/**
A texture made from a downloaded image. `width` and `height` are the
texture's, a power of two; the picture fills its top-left `imageWidth` by
`imageHeight` corner. Free it with `releaseImage` when it is no longer shown.
*/
export interface RemoteTexture extends TextureResource {
  readonly imageWidth: number;
  readonly imageHeight: number;
}

const inFlight = new Map<string, Promise<void>>();

/**
An uploaded texture shared by everyone showing the same image. It stays in
memory after its last user lets go, until the budget needs the room, so showing
it again skips reading it from the Memory Stick, the slow part on a PSP.
*/
interface Resident {
  key: string;
  texture: RemoteTexture;
  bytes: number;
  users: number;
}

/* In order of last use, oldest first. A cleared cache forgets its entries here,
   while byHandle still knows those in use, so they are freed when let go. */
const resident = new Map<string, Resident>();
const byHandle = new Map<number, Resident>();
const uploading = new Map<string, Promise<Resident>>();
const memory = { budget: DEFAULT_MEMORY_BUDGET };

function hash(text: string, seed: number): string {
  let value = seed;
  for (let index = 0; index < text.length; index += 1) {
    value = Math.imul(value ^ (text.codePointAt(index) ?? 0), FNV_PRIME);
  }
  return (value >>> 0).toString(16).padStart(8, '0');
}

function cacheKey(url: string, maxSide: number, psm?: number): string {
  const text = JSON.stringify([url, maxSide, psm]);
  return FNV_SEEDS.map((seed) => hash(text, seed)).join('');
}

function wireRequest(options: ImageOptions): WireImageRequest {
  const maxSide = Math.min(options.maxSide ?? DEFAULT_MAX_SIDE, MAX_SIDE);
  const pixels = options.pixels ?? 'auto';
  return {
    maxSide,
    psm: pixels === 'auto' ? undefined : PSM_BY_PIXELS[pixels],
  };
}

function isResident(url: string, options: ImageOptions): boolean {
  const { maxSide, psm } = wireRequest(options);
  return options.cache !== false && resident.has(cacheKey(url, maxSide, psm));
}

async function decode(
  url: string,
  options: ImageOptions,
  request: WireImageRequest
): Promise<string> {
  const delivery = await send(
    url,
    {
      headers: { Accept: ACCEPTED_TYPES, ...options.headers },
      userAgentProduct: options.userAgentProduct,
      timeoutMs: options.timeoutMs,
      maxBytes: options.maxBytes,
    },
    request
  );
  const path = outputPath(delivery.id, 'img');
  if (delivery.status < 200 || delivery.status >= 300) {
    rmSync(outputPath(delivery.id, 'body'), { force: true });
    throw new NetError('http', delivery.status);
  }
  if (delivery.image === undefined) {
    rmSync(path, { force: true });
    throw new NetError('protocol');
  }
  return path;
}

const readUint16 = (bytes: Uint8Array, offset: number): number =>
  bytes[offset] | (bytes[offset + 1] << 8);

function readTexture(path: string): Uint8Array | undefined {
  let bytes: Uint8Array;
  try {
    bytes = file(path).bytes();
  } catch {
    return undefined;
  }
  if (bytes.length < HEADER_BYTES) return undefined;
  const bytesPerPixel =
    bytes[4] === PSM_BY_PIXELS.rgba8888
      ? BYTES_PER_PIXEL_WITH_ALPHA
      : BYTES_PER_PIXEL;
  const pixels = readUint16(bytes, 0) * readUint16(bytes, 2) * bytesPerPixel;
  return bytes.length === HEADER_BYTES + pixels + TRAILER_BYTES
    ? bytes
    : undefined;
}

async function cached(
  key: string,
  download: (target: string) => Promise<void>
): Promise<Uint8Array> {
  const path = `${CACHE_DIRECTORY}/${key}.img`;
  const stored = readTexture(path);
  if (stored) return stored;
  const running = inFlight.get(key);
  if (running) await running;
  else {
    const loading = (async () => {
      mkdirSync(CACHE_DIRECTORY);
      await download(path);
    })();
    inFlight.set(key, loading);
    try {
      await loading;
    } finally {
      inFlight.delete(key);
    }
  }
  const bytes = readTexture(path);
  if (!bytes) throw new NetError('image');
  return bytes;
}

function upload(bytes: Uint8Array): { texture: RemoteTexture; bytes: number } {
  const entry = bytes.subarray(0, bytes.length - TRAILER_BYTES);
  const handle = getOps().uploadImgEntry?.(entry) ?? -1;
  if (handle < 0) throw new NetError('image');
  const texture = {
    handle,
    width: readUint16(bytes, 0),
    height: readUint16(bytes, 2),
    imageWidth: readUint16(bytes, entry.length),
    imageHeight: readUint16(bytes, entry.length + 2),
  };
  return { texture, bytes: entry.length };
}

function free(entry: Resident): void {
  byHandle.delete(entry.texture.handle);
  getOps().freeTexture?.(entry.texture.handle);
}

// Frees unused textures, least recently used first, until those left fit the budget.
function trim(): void {
  let total = 0;
  for (const entry of resident.values())
    if (entry.users === 0) total += entry.bytes;
  for (const [key, entry] of resident) {
    if (total <= memory.budget) return;
    if (entry.users > 0) continue;
    resident.delete(key);
    free(entry);
    total -= entry.bytes;
  }
}

function take(key: string, entry: Resident): RemoteTexture {
  entry.users += 1;
  resident.delete(key);
  resident.set(key, entry);
  return entry.texture;
}

type Upload = () => Promise<{ texture: RemoteTexture; bytes: number }>;

async function uploadResident(key: string, load: Upload): Promise<Resident> {
  try {
    const { texture, bytes } = await load();
    const entry = { key, texture, bytes, users: 0 };
    byHandle.set(texture.handle, entry);
    resident.set(key, entry);
    return entry;
  } finally {
    uploading.delete(key);
  }
}

async function residentTexture(
  key: string,
  load: Upload
): Promise<RemoteTexture> {
  const known = resident.get(key);
  if (known) return take(key, known);
  let pending = uploading.get(key);
  if (!pending) {
    pending = uploadResident(key, load);
    uploading.set(key, pending);
  }
  const texture = take(key, await pending);
  trim();
  return texture;
}

/**
Downloads an image (JPEG, PNG, the first frame of a GIF or WebP), lets the
loader decode and scale it, and uploads it as a texture.

@throws {NetError} Through the promise: `http` for a status outside 200 to
299, `image` for an undecodable picture, and the codes of `fetch`.
*/
export async function fetchImage(
  url: string,
  options: ImageOptions = {}
): Promise<RemoteTexture> {
  const request = wireRequest(options);
  const { maxSide, psm } = request;
  if (options.cache === false) {
    const path = await decode(url, options, request);
    try {
      const bytes = readTexture(path);
      if (!bytes) throw new NetError('image');
      return upload(bytes).texture;
    } finally {
      rmSync(path, { force: true });
    }
  }
  const key = cacheKey(url, maxSide, psm);
  return residentTexture(key, async () => {
    const bytes = await cached(key, async (target) => {
      const path = await decode(url, options, request);
      rmSync(target, { force: true });
      renameSync(path, target);
    });
    return upload(bytes);
  });
}

/**
Loads images into memory ahead of time, as baked images are, so a
`RemoteImage` with the same URL and options shows at once. Call it behind a
loading screen. Only what fits the memory budget stays (`setImageMemoryBudget`).

@returns The URLs that failed, with their errors.
*/
export async function preloadImages(
  urls: readonly string[],
  options: ImageOptions = {}
): Promise<{ url: string; error: unknown }[]> {
  const failed: { url: string; error: unknown }[] = [];
  for (const url of urls) {
    try {
      releaseImage(await fetchImage(url, options));
    } catch (error) {
      failed.push({ url, error });
    }
  }
  return failed;
}

/**
Lets go of a texture from `fetchImage`. `RemoteImage` lets go of its own. A
cached texture stays in memory for the next user until the budget needs the
room; one fetched with `cache: false` is freed at once.
*/
export function releaseImage(texture: RemoteTexture): void {
  const entry = byHandle.get(texture.handle);
  if (!entry) {
    getOps().freeTexture?.(texture.handle);
    return;
  }
  entry.users = Math.max(0, entry.users - 1);
  const isForgotten = resident.get(entry.key) !== entry;
  if (isForgotten && entry.users === 0) free(entry);
  else trim();
}

/**
Sets how many bytes of textures nobody shows may stay in memory for reuse.
Defaults to 4 MiB. Textures on screen are never freed.
*/
export function setImageMemoryBudget(bytes: number): void {
  memory.budget = Math.max(0, bytes);
  trim();
}

/**
Deletes every cached image, on the Memory Stick and in memory. Textures on
screen stay until they are let go.
*/
export function clearImageCache(): void {
  rmSync(CACHE_DIRECTORY, { recursive: true, force: true });
  for (const entry of resident.values()) if (entry.users === 0) free(entry);
  resident.clear();
}

/**
Props of `RemoteImage`.
*/
export interface RemoteImageProperties
  extends
    ImageOptions,
    Pick<ResourceImageProps, 'class' | 'style' | 'debugName'> {
  /**
  Image URL. Changing it loads the new image and frees the old texture.
  */
  src: string | undefined;
  /**
  Shown while the image loads.
  */
  fallback: () => JSX.Element;
  /**
  Shown when the image fails. Defaults to `fallback`.
  */
  errorFallback?: (error: unknown) => JSX.Element;
}

/**
An image from a URL. The box takes the picture's size unless `style` sets one.
*/
export function RemoteImage(properties: RemoteImageProperties): JSX.Element {
  const [state, setState] = createSignal<ResourceState<RemoteTexture>>(
    { status: 'pending' },
    { equals: false }
  );
  const slot = createResourceSlot<RemoteTexture>(() => setState(slot.state()));
  const shown = { texture: undefined as RemoteTexture | undefined };
  const release = (): void => {
    if (shown.texture) releaseImage(shown.texture);
    shown.texture = undefined;
  };
  let settle = nothing;
  createEffect(() => {
    const source = properties.src;
    const ticket = slot.begin();
    settle();
    release();
    if (!source) return;
    const options = untrack(() => ({
      maxSide: properties.maxSide,
      pixels: properties.pixels,
      cache: properties.cache,
      headers: properties.headers,
      userAgentProduct: properties.userAgentProduct,
      timeoutMs: properties.timeoutMs,
      maxBytes: properties.maxBytes,
    }));
    const load = (): void => {
      void (async () => {
        try {
          const texture = await fetchImage(source, options);
          if (slot.resolve(ticket, texture)) shown.texture = texture;
          else releaseImage(texture);
        } catch (error) {
          slot.reject(ticket, error);
        }
      })();
    };
    // A texture in memory shows at once, anything else waits for the src to stay a moment.
    if (isResident(source, options)) load();
    else settle = after(SETTLE_SECONDS, load);
  });
  onCleanup(() => {
    settle();
    slot.dispose();
    release();
  });
  return ResourceImage({
    state,
    fallback: properties.fallback,
    get errorFallback() {
      return properties.errorFallback ?? properties.fallback;
    },
    get class() {
      return properties.class;
    },
    get style() {
      const current = state();
      if (current.status !== 'ready') return properties.style;
      return {
        width: current.value.imageWidth,
        height: current.value.imageHeight,
        ...properties.style,
      };
    },
    get debugName() {
      return properties.debugName;
    },
  });
}
