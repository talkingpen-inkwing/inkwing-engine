import assert from 'node:assert/strict';
import test from 'node:test';

import {
  createNativeCpu,
  features,
  spaces,
  stateFields,
  statuses
} from '../vm/s9ke/node-cpu.mjs';

const pramStart = 0x4000;

test('the native CPU executes caller-provided synthetic instructions', () => {
  const cpu = createNativeCpu({ entry: pramStart, features: 0 });
  try {
    cpu.loadPram(pramStart, new Uint16Array([0xda2a, 0xc200, 0xffff]));
    assert.deepEqual(cpu.run(2), { executed: 2, status: statuses.OK });
    assert.equal(cpu.get(stateFields.R0), 42);
    assert.equal(cpu.state().registers[2], 42);
    assert.equal(cpu.step(), statuses.OK);
  } finally {
    cpu.close();
  }
});

test('images are copied and all three caller-provided banks are readable', () => {
  const nop = new Uint8Array([0xff, 0xff]);
  const cpu = createNativeCpu({ spi: nop, romLow: nop, romHigh: nop, features: 0 });
  try {
    nop.fill(0);
    assert.equal(cpu.read(spaces.PROGRAM, 0), 0xffff);
    assert.equal(cpu.read(spaces.PROGRAM, 0x280000), 0xffff);
    assert.equal(cpu.read(spaces.PROGRAM, 0x400000), 0xffff);
    cpu.loadImages({ spi: new Uint8Array([0x2a, 0]) });
    assert.equal(cpu.read(spaces.PROGRAM, 0x400000), 42);
  } finally {
    cpu.close();
  }
});

test('synchronous hooks can handle or fall through reads and writes', () => {
  const writes = [];
  const cpu = createNativeCpu({
    features: features.TRACE_ENABLE,
    hooks: {
      read(space, address) {
        if (space === spaces.IO && address === 7) return 0x1234;
      },
      write(space, address, value) {
        if (space === spaces.IO && address === 8) {
          writes.push([space, address, value]);
          return true;
        }
        return false;
      }
    }
  });
  try {
    assert.equal(cpu.read(spaces.IO, 7), 0x1234);
    cpu.write(spaces.IO, 8, 0xabcd);
    assert.deepEqual(writes, [[spaces.IO, 8, 0xabcd]]);
    cpu.write(spaces.RAM, 9, 0x55aa);
    assert.equal(cpu.read(spaces.RAM, 9), 0x55aa);
  } finally {
    cpu.close();
  }
});

test('the process-global C core permits one live owner and releases it on close', () => {
  const first = createNativeCpu();
  assert.throws(() => createNativeCpu(), /one native CPU/);
  first.close();
  const second = createNativeCpu();
  second.close();
  assert.throws(() => second.state(), /closed/);
});

test('step-level read hook failures use a deterministic word and release the lock', () => {
  const cpu = createNativeCpu({
    entry: pramStart,
    features: 0,
    hooks: {
      read(space) {
        if (space === spaces.PROGRAM) throw new Error('synthetic hook failure');
      }
    }
  });
  try {
    cpu.loadPram(pramStart, new Uint16Array([0xffff]));
    assert.throws(() => cpu.step(), /synthetic hook failure/);
    assert.deepEqual(cpu.state(), {
      pc: pramStart + 1,
      status: statuses.OK,
      steps: 1,
      lastPc: pramStart,
      lastOpcode: 0xffff,
      faultAddress: 0,
      ioReads: 0,
      ioWrites: 0,
      dmaCount: 0,
      pcmCount: 0,
      traceCount: 0,
      features: 0,
      breakPc: 0xffffffff,
      lastGroup: 0xffffffff,
      activeGroups: 0,
      romAuditMask: 0,
      registers: [0, 0, 0, 0, 0, 0, 0, 0],
      sarValue: 0xb000,
      eventCount: 0
    });
  } finally {
    cpu.close();
  }
});
