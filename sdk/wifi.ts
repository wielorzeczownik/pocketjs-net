import { file } from '@pocketjs/framework/fs';

import { networkPath, writeAtomically } from './net';

/**
Connection state. `off` means the Wi-Fi switch on the console is off.
*/
export type WifiState = 'off' | 'idle' | 'connecting' | 'connected';

/**
A network saved in the PSP settings.
*/
export interface WifiSavedNetwork {
  /**
  Slot number from 1 to 10, as in the PSP settings.
  */
  slot: number;
  ssid: string;
  /**
  The name given to the connection in the PSP settings.
  */
  name: string;
}

/**
Wi-Fi state reported by the loader.
*/
export interface WifiStatus {
  state: WifiState;
  /**
  Slot in use or preferred, 0 when none.
  */
  slot: number;
  /**
  Network name when connected.
  */
  ssid: string;
  /**
  Signal bars from 0 to 3.
  */
  strength: number;
  /**
  IP address when connected.
  */
  address: string;
  /**
  Networks saved in the PSP settings.
  */
  saved: WifiSavedNetwork[];
  /**
  Reason of the last failure, empty when there was none.
  */
  error: string;
}

const statusCache: { latest?: WifiStatus } = {};

function readStatus(): WifiStatus | undefined {
  // The loader replaces the file by removing it and renaming a new one in, so even the
  // existence check can fail mid-swap. An uncaught error in a frame stops a PocketJS app,
  // so any failure here means "no new state".
  try {
    const status = file(networkPath('wifi'));
    return status.exists() ? (status.json() as WifiStatus) : undefined;
  } catch {
    return undefined;
  }
}

/**
Wi-Fi control for apps running under the loader.
*/
export const wifi = {
  /**
  Returns the state from at most a few seconds ago, or `undefined` outside the loader.
  */
  status(): WifiStatus | undefined {
    statusCache.latest = readStatus() ?? statusCache.latest;
    return statusCache.latest;
  },

  /**
  Connects to the network in this slot. If it fails, later requests try it first, then the
  other saved networks.
  */
  connect(slot: number): void {
    writeAtomically(networkPath('connect'), String(slot));
  },
};
