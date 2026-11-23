import { beforeEach, expect, test } from 'vitest';

import {
  clearImageCache,
  fetchImage,
  preloadImages,
  releaseImage,
  setImageMemoryBudget,
} from '../../sdk/image';
import { NetError } from '../../sdk/net';
import { files, frameCallbacks, freed, uploads } from './test-platform';

const FRAMES_PER_POLL = 20;
const SIZE = { width: 50, height: 30, textureWidth: 64, textureHeight: 32 };
const ENTRY_BYTES = 8 + 64 * 32 * 2;

function textureFile(): Uint8Array {
  const bytes = new Uint8Array(ENTRY_BYTES + 4);
  const view = new DataView(bytes.buffer);
  view.setUint16(0, SIZE.textureWidth, true);
  view.setUint16(2, SIZE.textureHeight, true);
  view.setUint16(ENTRY_BYTES, SIZE.width, true);
  view.setUint16(ENTRY_BYTES + 2, SIZE.height, true);
  return bytes;
}

function requestPaths(): string[] {
  return files
    .keys()
    .filter((path) => path.endsWith('.req'))
    .toArray();
}

function runPoll(): void {
  for (let frame = 0; frame < FRAMES_PER_POLL; frame += 1) {
    for (const callback of frameCallbacks) callback();
  }
}

async function settleMicrotasks(): Promise<void> {
  for (let turn = 0; turn < 10; turn += 1) await Promise.resolve();
}

async function answerImage(
  result: Record<string, unknown>,
  output: 'img' | 'body' = 'img'
): Promise<Record<string, unknown>> {
  await settleMicrotasks();
  const requestPath = files.keys().find((path) => path.endsWith('.req'));
  if (requestPath === undefined) throw new Error('no request was written');
  const sent = JSON.parse(String(files.get(requestPath))) as Record<
    string,
    unknown
  >;
  files.delete(requestPath);
  const stem = requestPath.slice(0, -'.req'.length);
  files.set(`${stem}.${output}`, output === 'img' ? textureFile() : 'body');
  files.set(
    `${stem}.res`,
    JSON.stringify({
      error: 'ok',
      status: 200,
      bodyBytes: 6,
      head: '',
      ...result,
    })
  );
  runPoll();
  return sent;
}

beforeEach(() => {
  files.clear();
  files.set('net/ready', '1');
  clearImageCache();
  setImageMemoryBudget(4 * 1024 * 1024);
  uploads.length = 0;
  freed.length = 0;
});

test('sends image options and an Accept header', async () => {
  const texture = fetchImage('https://a.pl/a.png', {
    maxSide: 999,
    pixels: 'rgb565',
  });
  const sent = await answerImage({ image: SIZE });
  expect(sent.image).toEqual({ maxSide: 512, psm: 0 });
  const headers = sent.headers as Record<string, string>;
  expect(headers.Accept).toContain('image/webp');
  expect(await texture).toEqual({
    handle: 1,
    width: 64,
    height: 32,
    imageWidth: 50,
    imageHeight: 30,
  });
});

test('reuses the cached texture without the network', async () => {
  const first = fetchImage('https://a.pl/a.png');
  await answerImage({ image: SIZE });
  await first;
  const paths = files.keys().toArray();
  expect(paths.filter((path) => path.startsWith('img/'))).toHaveLength(1);
  expect(paths.filter((path) => path.startsWith('net/'))).toEqual([
    'net/ready',
  ]);

  // The card cache is under test here, so memory keeps nothing.
  setImageMemoryBudget(0);
  releaseImage(await first);
  const second = await fetchImage('https://a.pl/a.png');
  expect(requestPaths()).toHaveLength(0);
  expect(second.imageWidth).toBe(50);
  expect(uploads).toEqual([ENTRY_BYTES, ENTRY_BYTES]);
});

test('a texture shown again comes from memory, without reading the card', async () => {
  const first = fetchImage('https://a.pl/a.png');
  await answerImage({ image: SIZE });
  releaseImage(await first);
  expect(freed).toEqual([]);
  const again = await fetchImage('https://a.pl/a.png');
  expect(again.handle).toBe(1);
  expect(uploads).toEqual([ENTRY_BYTES]);
});

test('over budget, the least recently used unused texture is freed, never one on screen', async () => {
  setImageMemoryBudget(ENTRY_BYTES);
  const shown = fetchImage('https://a.pl/shown.png');
  await answerImage({ image: SIZE });
  await shown;
  const old = fetchImage('https://a.pl/old.png');
  await answerImage({ image: SIZE });
  releaseImage(await old);
  const recent = fetchImage('https://a.pl/recent.png');
  await answerImage({ image: SIZE });
  releaseImage(await recent);
  expect(freed).toEqual([2]);
  setImageMemoryBudget(0);
  expect(freed).toEqual([2, 3]);
});

test('downloads the same image once for parallel calls', async () => {
  const first = fetchImage('https://a.pl/a.png');
  const second = fetchImage('https://a.pl/a.png');
  await settleMicrotasks();
  expect(requestPaths()).toHaveLength(1);
  await answerImage({ image: SIZE });
  const textures = await Promise.all([first, second]);
  expect(textures.map((texture) => texture.handle)).toEqual([1, 1]);
  expect(uploads).toEqual([ENTRY_BYTES]);
});

test('different options are cached apart', async () => {
  const small = fetchImage('https://a.pl/a.png', { maxSide: 64 });
  await answerImage({ image: SIZE });
  await small;
  const large = fetchImage('https://a.pl/a.png', { maxSide: 128 });
  await settleMicrotasks();
  expect(requestPaths()).toHaveLength(1);
  await answerImage({ image: SIZE });
  await large;
});

test('an error status rejects with http and leaves nothing behind', async () => {
  const texture = fetchImage('https://a.pl/missing.png');
  await answerImage({ status: 404 }, 'body');
  await expect(texture).rejects.toBeInstanceOf(NetError);
  await expect(texture).rejects.toMatchObject({ code: 'http', status: 404 });
  expect(files.keys().toArray()).toEqual(['net/ready']);
});

test('an undecodable picture rejects with image', async () => {
  const texture = fetchImage('https://a.pl/broken.png');
  await answerImage({ error: 'image' });
  await expect(texture).rejects.toMatchObject({ code: 'image' });
  expect(files.keys().toArray()).toEqual(['net/ready']);
});

test('without cache the texture file is removed after upload', async () => {
  const texture = fetchImage('https://a.pl/a.png', { cache: false });
  await answerImage({ image: SIZE });
  await texture;
  expect(files.keys().toArray()).toEqual(['net/ready']);
});

test('clearing the cache forces a new download', async () => {
  const first = fetchImage('https://a.pl/a.png');
  await answerImage({ image: SIZE });
  await first;
  clearImageCache();
  const second = fetchImage('https://a.pl/a.png');
  await settleMicrotasks();
  expect(requestPaths()).toHaveLength(1);
  await answerImage({ image: SIZE });
  await second;
});

test('an old cache file without the size is downloaded again', async () => {
  const first = fetchImage('https://a.pl/a.png');
  await answerImage({ image: SIZE });
  setImageMemoryBudget(0);
  releaseImage(await first);
  const path = files.keys().find((key) => key.startsWith('img/')) ?? '';
  files.set(path, textureFile().subarray(0, ENTRY_BYTES));
  const second = fetchImage('https://a.pl/a.png');
  await settleMicrotasks();
  expect(requestPaths()).toHaveLength(1);
  await answerImage({ image: SIZE });
  const downloaded = await second;
  expect(downloaded.imageWidth).toBe(50);
});

test('preloaded images stay in memory and failures are listed', async () => {
  const preload = preloadImages(['https://a.pl/a.png', 'https://a.pl/b.png']);
  await answerImage({ image: SIZE });
  await answerImage({ status: 404 }, 'body');
  const failed = await preload;
  expect(failed.map((entry) => entry.url)).toEqual(['https://a.pl/b.png']);
  const shown = await fetchImage('https://a.pl/a.png');
  expect(shown.handle).toBe(1);
  expect(uploads).toEqual([ENTRY_BYTES]);
});
