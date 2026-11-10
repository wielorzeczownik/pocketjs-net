export const files = new Map<string, string>();
export const frameCallbacks: (() => void)[] = [];

const isPresent = (path: string): boolean => files.has(path);
export { isPresent as existsSync };

export const file = (path: string) => ({
  json: () => JSON.parse(files.get(path) ?? '') as unknown,
});

export const renameSync = (from: string, target: string): void => {
  files.set(target, files.get(from) ?? '');
  files.delete(from);
};

export const rmSync = (path: string): void => {
  files.delete(path);
};

export const write = (path: string, data: string): void => {
  files.set(path, data);
};

export const onFrame = (callback: () => void): void => {
  frameCallbacks.push(callback);
};

export const createRoot = <T>(body: (dispose: () => void) => T): T =>
  body(() => {});
