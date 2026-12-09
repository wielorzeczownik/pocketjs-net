import {
  existsSync,
  file,
  renameSync,
  rmSync,
  write,
} from '@pocketjs/framework/fs';
import { onFrame } from '@pocketjs/framework/lifecycle';
import { createRoot } from 'solid-js';

// The app and the loader talk through files in net/ inside the game's data directory:
//   <id>.in        request body, written before <id>.req
//   <id>.req       request as JSON, the loader reads and removes it
//   <id>.body      response body, written while downloading
//   <id>.img       decoded texture of an image request, replaces the body
//   <id>.res       {error, status, bodyBytes, head, image}, appears last, so the body is complete
//   ready          exists while a loader serves this protocol
//   wifi, connect  Wi-Fi status and the network choice
const NETWORK_DIRECTORY = 'net/';
// Each poll stats the Memory Stick from the frame loop. While the loader downloads or
// decodes, the card is busy and a stat can hold the frame for tens of ms, so three polls a
// second: an answer waits a third of a second at most, little next to a download.
const POLL_EVERY_FRAMES = 20;
// Covers joining Wi-Fi in the loader (about 45 s), which happens before the deadline starts.
const ANSWER_MARGIN_MS = 75_000;
const DEFAULT_TIMEOUT_MS = 30_000;
const TEXT_CONTENT_TYPE = 'text/plain;charset=UTF-8';

/**
HTTP methods the loader accepts.
*/
export type NetMethod =
  'GET' | 'HEAD' | 'POST' | 'PUT' | 'PATCH' | 'DELETE' | 'OPTIONS';

/**
Why a request failed. An HTTP error status is not a failure.
*/
export type NetErrorCode =
  | 'unavailable'
  | 'invalid_request'
  | 'dns'
  | 'connect'
  | 'tls'
  | 'timeout'
  | 'redirect'
  | 'response_too_large'
  | 'protocol'
  | 'image'
  | 'http'
  | 'other';

/**
The error `fetch` rejects with.
*/
export class NetError extends Error {
  /**
  The reason for the failure.
  */
  readonly code: NetErrorCode;
  /**
  The HTTP status, for the `http` code only.
  */
  readonly status?: number;
  constructor(code: NetErrorCode, status?: number) {
    super(status === undefined ? `net: ${code}` : `net: ${code} ${status}`);
    this.code = code;
    this.status = status;
  }
}

/**
Options of a single request.
*/
export interface FetchOptions {
  /**
  Defaults to `GET`.
  */
  method?: NetMethod;
  /**
  Request headers. `Host`, `Connection`, `Content-Length`, `Transfer-Encoding` and
  `Accept-Encoding` are refused. `User-Agent` replaces the whole default, including the
  device and TLS details.
  */
  headers?: Record<string, string>;
  /**
  Replaces only the product at the start of the default User-Agent, the device and TLS
  details stay: `MyApp/2 (PSP-3000; 04g; 6.61) mbedTLS/3.6.7`. A `User-Agent` header takes
  precedence.
  */
  userAgentProduct?: string;
  /**
  Up to 64 KiB. Text without a `Content-Type` is sent as `text/plain;charset=UTF-8`.
  */
  body?: string | Uint8Array;
  /**
  Deadline of the whole request including redirects. Defaults to 30 s, capped at 120 s.
  */
  timeoutMs?: number;
  /**
  Response size limit. Defaults to 128 KiB, capped at 256 KiB.
  */
  maxBytes?: number;
}

/**
A finished response. The body lives in a file on the Memory Stick and can be
read once: call exactly one of `text`, `json`, `bytes` or `discard`.
*/
export interface NetResponse {
  /**
  HTTP status code.
  */
  readonly status: number;
  /**
  True for a status from 200 to 299.
  */
  readonly ok: boolean;
  /**
  Returns a response header, the name is case-insensitive.
  */
  header(name: string): string | undefined;
  /**
  Reads the body as UTF-8 text.
  */
  text(): string;
  /**
  Reads the body as JSON.
  */
  json<T = unknown>(): T;
  /**
  Reads the body as raw bytes.
  */
  bytes(): Uint8Array;
  /**
  Deletes the body without reading it.
  */
  discard(): void;
}

/**
Size of a decoded image, as the loader reports it.
*/
export interface WireImage {
  width: number;
  height: number;
  textureWidth: number;
  textureHeight: number;
}

/**
What the loader answered, for modules built on top of `fetch`.
*/
export interface Delivery {
  id: number;
  status: number;
  head: string;
  image?: WireImage;
}

/**
Image decoding the loader does after the download.
*/
export interface WireImageRequest {
  maxSide: number;
  psm?: number;
}

interface Pending {
  id: number;
  giveUpAt: number;
  resolve: (delivery: Delivery) => void;
  reject: (error: NetError) => void;
}

interface WireResult {
  error: NetErrorCode | 'ok';
  status: number;
  bodyBytes: number;
  head: string;
  image?: WireImage;
}

const pending: Pending[] = [];
const abandoned = new Set<number>();
const queue = { frames: 0, isPolling: false, nextId: 1 };

/**
Path of a file in the directory shared with the loader.
*/
export function networkPath(name: string): string {
  return `${NETWORK_DIRECTORY}${name}`;
}

/**
Writes a file the loader reads, under a temporary name first so it never sees half of it.
*/
export function writeAtomically(path: string, data: string | Uint8Array): void {
  write(`${path}.part`, data);
  renameSync(`${path}.part`, path);
}

/**
Tells whether the app runs under the loader, which is what provides the network.
*/
export function isNetworkAvailable(): boolean {
  return existsSync(networkPath('ready'));
}

function makeResponse(id: number, status: number, head: string): NetResponse {
  const bodyPath = outputPath(id, 'body');
  const headers: Record<string, string> = {};
  for (const line of head.split('\r\n').slice(1)) {
    const colon = line.indexOf(':');
    if (colon > 0) {
      headers[line.slice(0, colon).toLowerCase()] = line
        .slice(colon + 1)
        .trim();
    }
  }
  let isConsumed = false;
  const take = <T>(read: (path: string) => T): T => {
    if (isConsumed) throw new NetError('other');
    isConsumed = true;
    const value = read(bodyPath);
    rmSync(bodyPath, { force: true });
    return value;
  };
  return {
    status,
    ok: status >= 200 && status < 300,
    header: (name) => headers[name.toLowerCase()],
    text: () => take((path) => file(path).text()),
    json: <T>() => take((path) => file(path).json() as T),
    bytes: () => take((path) => file(path).bytes()),
    discard: () => take((path) => path),
  };
}

function removeOutputs(id: number): void {
  rmSync(outputPath(id, 'body'), { force: true });
  rmSync(outputPath(id, 'img'), { force: true });
}

function settle(request: Pending, resultPath: string): void {
  try {
    const result = file(resultPath).json() as WireResult;
    if (result.error !== 'ok') throw new NetError(result.error);
    if (typeof result.status !== 'number' || typeof result.head !== 'string') {
      throw new NetError('protocol');
    }
    request.resolve({
      id: request.id,
      status: result.status,
      head: result.head,
      image: result.image,
    });
  } catch (error) {
    removeOutputs(request.id);
    request.reject(
      error instanceof NetError ? error : new NetError('protocol')
    );
  } finally {
    rmSync(resultPath, { force: true });
  }
}

function abandon(id: number): void {
  rmSync(networkPath(`${id}.req`), { force: true });
  rmSync(networkPath(`${id}.in`), { force: true });
  abandoned.add(id);
}

function sweepAbandoned(): void {
  for (const id of abandoned) {
    const resultPath = networkPath(`${id}.res`);
    if (!existsSync(resultPath)) continue;
    rmSync(resultPath, { force: true });
    removeOutputs(id);
    abandoned.delete(id);
  }
}

function poll(): void {
  if (pending.length === 0 && abandoned.size === 0) return;
  queue.frames += 1;
  if (queue.frames < POLL_EVERY_FRAMES) return;
  queue.frames = 0;
  sweepAbandoned();
  if (pending.length === 0) return;
  const request = pending[0];
  const resultPath = networkPath(`${request.id}.res`);
  if (existsSync(resultPath)) {
    pending.shift();
    settle(request, resultPath);
  } else if (Date.now() > request.giveUpAt) {
    pending.shift();
    abandon(request.id);
    request.reject(new NetError('timeout'));
  }
}

function requestHeaders(options: FetchOptions): Record<string, string> {
  const headers = { ...options.headers };
  const hasContentType = Object.keys(headers).some(
    (name) => name.toLowerCase() === 'content-type'
  );
  if (!hasContentType && typeof options.body === 'string') {
    headers['Content-Type'] = TEXT_CONTENT_TYPE;
  }
  return headers;
}

/**
Path of a file the loader left for request `id`, such as `img` or `body`.
*/
export function outputPath(id: number, kind: 'body' | 'img'): string {
  return networkPath(`${id}.${kind}`);
}

/**
Queues a request for the loader and resolves with its raw answer. Prefer `fetch`.
*/
export function send(
  url: string,
  options: FetchOptions & { image?: WireImageRequest } = {}
): Promise<Delivery> {
  return new Promise((resolve, reject) => {
    if (!isNetworkAvailable()) {
      reject(new NetError('unavailable'));
      return;
    }
    if (!queue.isPolling) {
      queue.isPolling = true;
      // Its own root, because under the calling component polling would die with it.
      createRoot(() => onFrame(poll));
    }
    const id = queue.nextId;
    queue.nextId += 1;
    if (options.body !== undefined) {
      write(networkPath(`${id}.in`), options.body);
    }
    const request = {
      method: options.method ?? 'GET',
      url,
      headers: requestHeaders(options),
      userAgentProduct: options.userAgentProduct,
      timeoutMs: options.timeoutMs ?? 0,
      maxBytes: options.maxBytes ?? 0,
      image: options.image,
    };
    writeAtomically(networkPath(`${id}.req`), JSON.stringify(request));
    const previous =
      pending.length > 0 ? pending[pending.length - 1].giveUpAt : Date.now();
    const giveUpAt =
      previous + (options.timeoutMs ?? DEFAULT_TIMEOUT_MS) + ANSWER_MARGIN_MS;
    pending.push({ id, giveUpAt, resolve, reject });
  });
}

/**
Performs an HTTPS request. Requests run one at a time, in the order they were made.

@returns A promise fulfilled with the response, also for an HTTP error status.
@throws {NetError} Through the promise, when the request cannot be completed.
*/
export async function fetch(
  url: string,
  options: FetchOptions = {}
): Promise<NetResponse> {
  const delivery = await send(url, options);
  return makeResponse(delivery.id, delivery.status, delivery.head);
}
