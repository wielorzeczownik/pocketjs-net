import { beforeEach, expect, test, vi as vitest } from 'vitest';

import { fetch, type FetchOptions, NetError } from '../../sdk/net';
import { files, frameCallbacks } from './test-platform';

const FRAMES_PER_POLL = 20;
const LONGER_THAN_ANY_DEADLINE_MS = 300_000;
const COMPLETE_RESULT = JSON.stringify({
  error: 'ok',
  status: 200,
  bodyBytes: 4,
  head: 'HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n\r\n',
});

function findRequestPath(): string {
  const requestPath = files.keys().find((path) => path.endsWith('.req'));
  if (requestPath === undefined) throw new Error('no request was written');
  return requestPath;
}

function runPoll(): void {
  for (let frame = 0; frame < FRAMES_PER_POLL; frame += 1) {
    for (const callback of frameCallbacks) callback();
  }
}

function answerRequest(content: string): string {
  const requestPath = findRequestPath();
  files.delete(requestPath);
  const stem = requestPath.slice(0, -'.req'.length);
  files.set(`${stem}.res`, content);
  files.set(`${stem}.body`, 'body');
  runPoll();
  return stem;
}

async function failureOf(answer: Promise<unknown>): Promise<unknown> {
  try {
    await answer;
  } catch (error) {
    return error;
  }
  throw new Error('the request did not fail');
}

async function sentHeaders(
  options: FetchOptions
): Promise<Record<string, string>> {
  const answer = fetch('https://a.pl/', options);
  const sent = JSON.parse(files.get(findRequestPath()) as string) as {
    headers: Record<string, string>;
  };
  answerRequest(COMPLETE_RESULT);
  await answer;
  return sent.headers;
}

beforeEach(() => {
  files.clear();
  files.set('net/ready', '1');
});

test('resolves a complete result', async () => {
  const answer = fetch('https://a.pl/');
  answerRequest(
    JSON.stringify({
      error: 'ok',
      status: 200,
      bodyBytes: 4,
      head: 'HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n\r\n',
    })
  );
  const response = await answer;
  expect(response.ok).toBe(true);
  expect(response.header('content-type')).toBe('text/plain');
});

test('rejects with the error reported by the loader', async () => {
  const answer = fetch('https://a.pl/');
  const stem = answerRequest(
    JSON.stringify({ error: 'dns', status: 0, bodyBytes: 0, head: '' })
  );
  expect(await failureOf(answer)).toMatchObject({ code: 'dns' });
  expect(files.has(`${stem}.body`)).toBe(false);
});

test('rejects a damaged result instead of hanging', async () => {
  const answer = fetch('https://a.pl/');
  const stem = answerRequest('{"error":"ok","sta');
  const error = await failureOf(answer);
  expect(error).toBeInstanceOf(NetError);
  expect(error).toMatchObject({ code: 'protocol' });
  expect(files.has(`${stem}.res`)).toBe(false);
  expect(files.has(`${stem}.body`)).toBe(false);
});

test('rejects a result without the response head', async () => {
  const answer = fetch('https://a.pl/');
  answerRequest(JSON.stringify({ error: 'ok', status: 200, bodyBytes: 0 }));
  expect(await failureOf(answer)).toMatchObject({ code: 'protocol' });
});

test('reports a loader that never answers as a timeout', async () => {
  const answer = fetch('https://a.pl/');
  const clock = vitest
    .spyOn(Date, 'now')
    .mockReturnValue(Date.now() + LONGER_THAN_ANY_DEADLINE_MS);
  runPoll();
  clock.mockRestore();
  expect(await failureOf(answer)).toMatchObject({ code: 'timeout' });
});

test('removes files of a request answered after its timeout', async () => {
  const answer = fetch('https://a.pl/');
  const stem = findRequestPath().slice(0, -'.req'.length);
  files.set(`${stem}.body`, 'body');
  const clock = vitest
    .spyOn(Date, 'now')
    .mockReturnValue(Date.now() + LONGER_THAN_ANY_DEADLINE_MS);
  runPoll();
  clock.mockRestore();
  expect(await failureOf(answer)).toMatchObject({ code: 'timeout' });
  expect(files.has(`${stem}.req`)).toBe(false);
  files.set(`${stem}.res`, COMPLETE_RESULT);
  runPoll();
  expect(files.has(`${stem}.res`)).toBe(false);
  expect(files.has(`${stem}.body`)).toBe(false);
});

test('labels a text body as plain text by default', async () => {
  expect(await sentHeaders({ method: 'POST', body: 'text' })).toEqual({
    'Content-Type': 'text/plain;charset=UTF-8',
  });
});

test('keeps a content type chosen by the caller', async () => {
  const headers = { 'content-type': 'application/json' };
  expect(await sentHeaders({ method: 'POST', body: '{}', headers })).toEqual(
    headers
  );
});

test('adds no content type to a binary body', async () => {
  const body = new Uint8Array(1);
  expect(await sentHeaders({ method: 'POST', body })).toEqual({});
});

test('sends the product apart from a full User-Agent header', async () => {
  const answer = fetch('https://a.pl/', {
    userAgentProduct: 'MyApp/2',
    headers: { 'User-Agent': 'Bot/1' },
  });
  const sent = JSON.parse(files.get(findRequestPath()) as string) as {
    userAgentProduct?: string;
    headers: Record<string, string>;
  };
  answerRequest(COMPLETE_RESULT);
  await answer;
  expect(sent.userAgentProduct).toBe('MyApp/2');
  expect(sent.headers).toEqual({ 'User-Agent': 'Bot/1' });
});
