import { createHash } from 'node:crypto';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [directory] = process.argv.slice(2);
const manifestPath = join(directory, 'runtime.json');
const manifest = JSON.parse(readFileSync(manifestPath, 'utf8'));
const program = readFileSync(join(directory, 'EBOOT.PBP'));
manifest.files['EBOOT.PBP'] = {
  bytes: program.length,
  sha256: createHash('sha256').update(program).digest('hex'),
};
writeFileSync(manifestPath, `${JSON.stringify(manifest, null, 2)}\n`);
