import { fileURLToPath } from 'node:url';

import { defineConfig } from 'vitest/config';

const platform = fileURLToPath(
  new URL('tests/sdk/test-platform.ts', import.meta.url)
);

export default defineConfig({
  test: {
    dir: 'tests/sdk',
    alias: {
      '@pocketjs/framework/clock': platform,
      '@pocketjs/framework/fs': platform,
      '@pocketjs/framework/host': platform,
      '@pocketjs/framework/resource': platform,
      '@pocketjs/framework/resource-state': platform,
      '@pocketjs/framework/lifecycle': platform,
      'solid-js': platform,
    },
  },
});
