import assert from 'node:assert/strict';
import { access, readFile } from 'node:fs/promises';
import test from 'node:test';

import { createOriginalOpticalHle } from '../rom/sn95303/hle/optical.mjs';
import { encodeRecordingWav } from '../rom/sn95303/hle/recording-ima.mjs';
import { createCore } from '../vm/s9ke/function-fixture.mjs';

test('firmware identity stays outside the chip profile', async () => {
  const profile = await readFile(new URL('../rom/sn95303/profile.ts', import.meta.url), 'utf8');
  assert.doesNotMatch(profile, /(?:sha256|\.rom\b|rom-v\d|\bfile\s*:)/i);
  assert.match(profile, /low:\{bytes:32768,startWord:0,limitWord:0x4000\}/);
  assert.match(profile, /high:\{bytes:98304,startWord:0x280000,limitWord:0x28c000\}/);
});

test('firmware-derived HLE policy must be supplied by the caller', () => {
  const core = {};
  const gpio = {};
  assert.throws(() => createOriginalOpticalHle(core, gpio), /explicit compatiblePeer policy/);
  assert.throws(() => createOriginalOpticalHle(core, gpio, { compatiblePeer: true }), /repeatWakeCaller/);
  assert.doesNotThrow(() => createOriginalOpticalHle(core, gpio, { compatiblePeer: false }));
  assert.doesNotThrow(() => createOriginalOpticalHle(core, gpio, { compatiblePeer: true, repeatWakeCaller: 0x4000 }));

  const samples = new Int16Array(121);
  assert.throws(() => encodeRecordingWav(samples), /explicit nonnegative skip/);
  assert.equal(encodeRecordingWav(samples, { skipSamples: 0 }).byteLength, 512);
});

test('generic Do/Loop instruction semantics survive the boundary cleanup', async () => {
  await access(new URL('../vm/s9ke/native/s9-loop-control.inc', import.meta.url));
  const core = await createCore();
  const base = 0x4000;
  const words = [0xfc02, 0xffff, 0xfffc, 0xffff];
  core.s9_reset(base);
  words.forEach((word, index) => core.s9_write(0, base + index, word));
  for (let step = 0; step < 7; step++) assert.equal(core.s9_step(), 0);
  assert.equal(core.s9_get(0), base + 3);
  assert.equal(core.s9_get(2), 7);
  assert.equal(typeof core.s9_loop_guard_irq, 'function');
});
