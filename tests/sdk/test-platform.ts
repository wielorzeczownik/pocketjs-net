export const files = new Map<string, string | Uint8Array>();
// Paths whose native stat fails, as it can while the loader swaps a file.
const failingStats = new Set<string>();
export const failStat = (path: string): void => {
  failingStats.add(path);
};
export const clearFailingStats = (): void => {
  failingStats.clear();
};
export const frameCallbacks: (() => void)[] = [];

const isPresent = (path: string): boolean => files.has(path);
export { isPresent as existsSync };

export const uploads: number[] = [];
export const freed: number[] = [];

export const file = (path: string) => ({
  exists: (): boolean => {
    if (failingStats.has(path))
      throw new Error(`fs: stat ${path}: Unknown error`);
    return files.has(path);
  },
  json: () => JSON.parse(String(files.get(path) ?? '')) as unknown,
  bytes: (): Uint8Array => {
    const content = files.get(path);
    if (content === undefined) throw new Error(`fs: read ${path}: missing`);
    return typeof content === 'string'
      ? new TextEncoder().encode(content)
      : content;
  },
});

// Like the PSP runtime, which refuses empty path segments such as a trailing slash.
const checkPath = (path: string): void => {
  if (path.split('/').includes('')) throw new Error(`fs: invalid path ${path}`);
};

export const mkdirSync = (path: string): void => {
  checkPath(path);
};

export const getOps = () => ({
  uploadImgEntry: (bytes: Uint8Array): number => {
    uploads.push(bytes.length);
    return uploads.length;
  },
  freeTexture: (handle: number): void => {
    freed.push(handle);
  },
});

export const renameSync = (from: string, target: string): void => {
  files.set(target, files.get(from) ?? '');
  files.delete(from);
};

export const rmSync = (
  path: string,
  options?: { recursive?: boolean }
): void => {
  checkPath(path);
  files.delete(path);
  if (options?.recursive) {
    for (const key of files.keys()) {
      if (key.startsWith(path)) files.delete(key);
    }
  }
};

export const write = (path: string, data: string): void => {
  files.set(path, data);
};

export const onFrame = (callback: () => void): void => {
  frameCallbacks.push(callback);
};

export const createRoot = <T>(body: (dispose: () => void) => T): T =>
  body(() => {});

export const createResourceSlot = (): never => {
  throw new Error('not used by these tests');
};

const nothing = (): void => {};
export const after = (): (() => void) => nothing;

export const ResourceImage = createResourceSlot;
export const createEffect = createResourceSlot;
export const createSignal = createResourceSlot;
export const onCleanup = createResourceSlot;
export const untrack = createResourceSlot;
