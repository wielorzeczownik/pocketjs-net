import {
  existsSync,
  file,
  mkdirSync,
  renameSync,
  rmSync,
  write,
} from '@pocketjs/framework/fs';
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
  type WireImage,
  type WireImageRequest,
} from './net';

// No trailing slash: the PSP runtime refuses paths with an empty segment.
const CACHE_DIRECTORY = 'img';
const DEFAULT_MAX_SIDE = 256;
const MAX_SIDE = 512;
const ACCEPTED_TYPES = 'image/jpeg,image/png,image/gif,image/webp';
const PSM_BY_PIXELS = { rgb565: 0, rgba8888: 3 } as const;
const FNV_PRIME = 16_777_619;
const FNV_SEEDS = [2_166_136_261, 3_735_928_559] as const;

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

const inFlight = new Map<string, Promise<WireImage>>();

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

interface Decoded {
  path: string;
  size: WireImage;
}

async function decode(
  url: string,
  options: ImageOptions,
  request: WireImageRequest
): Promise<Decoded> {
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
  return { path, size: delivery.image };
}

async function cached(
  key: string,
  load: (target: string) => Promise<WireImage>
): Promise<WireImage> {
  const texturePath = `${CACHE_DIRECTORY}/${key}.img`;
  const sizePath = `${CACHE_DIRECTORY}/${key}.json`;
  if (existsSync(sizePath) && existsSync(texturePath)) {
    return file(sizePath).json() as WireImage;
  }
  const running = inFlight.get(key);
  if (running) return running;
  const loading = (async () => {
    mkdirSync(CACHE_DIRECTORY);
    const size = await load(texturePath);
    write(sizePath, JSON.stringify(size));
    return size;
  })();
  inFlight.set(key, loading);
  try {
    return await loading;
  } finally {
    inFlight.delete(key);
  }
}

function upload(path: string, size: WireImage): RemoteTexture {
  const handle = getOps().uploadImgEntry?.(file(path).bytes()) ?? -1;
  if (handle < 0) throw new NetError('image');
  return {
    handle,
    width: size.textureWidth,
    height: size.textureHeight,
    imageWidth: size.width,
    imageHeight: size.height,
  };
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
  const maxSide = Math.min(options.maxSide ?? DEFAULT_MAX_SIDE, MAX_SIDE);
  const pixels = options.pixels ?? 'auto';
  const psm = pixels === 'auto' ? undefined : PSM_BY_PIXELS[pixels];
  const request = { maxSide, psm };
  if (options.cache === false) {
    const decoded = await decode(url, options, request);
    try {
      return upload(decoded.path, decoded.size);
    } finally {
      rmSync(decoded.path, { force: true });
    }
  }
  const key = cacheKey(url, maxSide, psm);
  const size = await cached(key, async (target) => {
    const decoded = await decode(url, options, request);
    rmSync(target, { force: true });
    renameSync(decoded.path, target);
    return decoded.size;
  });
  return upload(`${CACHE_DIRECTORY}/${key}.img`, size);
}

/**
Frees a texture from `fetchImage`. `RemoteImage` frees its own.
*/
export function releaseImage(texture: RemoteTexture): void {
  getOps().freeTexture?.(texture.handle);
}

/**
Deletes every cached image.
*/
export function clearImageCache(): void {
  rmSync(CACHE_DIRECTORY, { recursive: true, force: true });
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
  createEffect(() => {
    const source = properties.src;
    const ticket = slot.begin();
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
    void (async () => {
      try {
        const texture = await fetchImage(source, options);
        if (slot.resolve(ticket, texture)) shown.texture = texture;
        else releaseImage(texture);
      } catch (error) {
        slot.reject(ticket, error);
      }
    })();
  });
  onCleanup(() => {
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
