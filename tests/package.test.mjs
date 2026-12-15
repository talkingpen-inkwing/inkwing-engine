import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtemp, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import test from 'node:test';
import engine from '../packages/engine/package.json' with { type: 'json' };

const name = engine.name.replace(/^@/, '').replace('/', '-');
const tarball = fileURLToPath(new URL(`../build/${name}-${engine.version}.tgz`, import.meta.url));

test('the npm tarball contains only Engine code, notices and its generated runtime', () => {
  const paths = execFileSync('tar', ['-tzf', tarball], { encoding: 'utf8' }).trim().split('\n');
  const packageFiles = new Set([
    'package.json', 'README.md', 'DISCLAIMER.md', 'LICENSE', 'THIRD_PARTY_NOTICES.md',
    'build/firmware/manifest.json', 'build/firmware/s9ke.wasm', 'scripts/build-native.mjs'
  ]);
  const source = /^(?:compiler|rom\/sn95303|vm\/s9ke)\/(?:[-a-z0-9_]+\/)*[-a-z0-9_.]+\.(?:js|mjs|ts|mts|c|h|inc)$/i;
  const outOfScope = paths.filter(path => {
    if (!path.startsWith('package/')) return true;
    const file = path.slice('package/'.length);
    return !packageFiles.has(file) && !source.test(file);
  });
  assert.deepEqual(outOfScope, [], 'Unexpected release files');
  assert.ok(paths.includes('package/build/firmware/s9ke.wasm'));
});

test('the npm tarball can execute S9KE instructions from a clean install', async () => {
  const directory = await mkdtemp(join(tmpdir(), 'inkwing-engine-package-'));
  try {
    await writeFile(join(directory, 'package.json'), '{"private":true}\n');
    execFileSync('npm', ['install', '--offline', '--ignore-scripts', '--no-audit', '--no-fund', tarball], {
      cwd: directory
    });
    execFileSync(process.execPath, ['--input-type=module', '-e', `
      import assert from 'node:assert/strict';
      import { createCore } from '@inkwing/engine';
      import { enc } from '@inkwing/engine/compiler/encoder.js';
      import { createOriginalAudioHle } from '@inkwing/engine/rom/sn95303/hle/audio.mjs';
      import { createOriginalSdHle } from '@inkwing/engine/rom/sn95303/hle/sd.mjs';
      const cpu = await createCore();
      const base = 0x4000;
      cpu.s9_reset(base);
      const words = enc.imm(2, 42);
      words.forEach((word, index) => cpu.s9_write(0, base + index, word));
      words.forEach(() => cpu.s9_step());
      assert.equal(cpu.s9_get(18), 42);
      assert.equal(typeof createOriginalAudioHle, 'function');
      assert.equal(typeof createOriginalSdHle, 'function');
    `], { cwd: directory });
  } finally {
    await rm(directory, { recursive: true, force: true });
  }
});
