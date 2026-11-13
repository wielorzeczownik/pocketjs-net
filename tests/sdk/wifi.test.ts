import { beforeEach, expect, test } from 'vitest';

import { wifi } from '../../sdk/wifi';
import { clearFailingStats, failStat, files } from './test-platform';

const CONNECTED = {
  state: 'connected',
  slot: 1,
  ssid: 'home',
  strength: 3,
  address: '',
  saved: [{ slot: 1, ssid: 'home', name: 'Home' }],
  error: '',
};

beforeEach(() => {
  files.clear();
  clearFailingStats();
});

test('status keeps the last state when the loader is swapping the file', () => {
  files.set('net/wifi', JSON.stringify(CONNECTED));
  expect(wifi.status()?.ssid).toBe('home');

  failStat('net/wifi');
  expect(() => wifi.status()).not.toThrow();
  expect(wifi.status()?.ssid).toBe('home');
});

test('status keeps the last state when the file is half written', () => {
  files.set('net/wifi', JSON.stringify(CONNECTED));
  wifi.status();
  files.set('net/wifi', '{"state":"conn');
  expect(wifi.status()?.state).toBe('connected');
});
