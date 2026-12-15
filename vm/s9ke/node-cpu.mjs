import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';

const require = createRequire(import.meta.url);
const target = `${process.platform}-${process.arch}`;
const addonUrl = new URL(`../../build/native/${target}/s9ke.node`, import.meta.url);

let addon;
try {
  addon = require(fileURLToPath(addonUrl));
} catch (error) {
  if (error?.code !== 'MODULE_NOT_FOUND') throw error;
  throw new Error(
    `The native CPU backend is not built for ${target}. Reinstall without --ignore-scripts or run "node scripts/build-native.mjs".`,
    { cause: error }
  );
}

export const spaces = Object.freeze({ PROGRAM: 0, RAM: 1, IO: 2 });
export const imageKinds = Object.freeze({ SPI: 0, ROM_LOW: 1, ROM_HIGH: 2 });
export const statuses = Object.freeze({
  OK: 0,
  UNKNOWN_OPCODE: 1,
  FETCH_FAULT: 2,
  MEMORY_FAULT: 3,
  UNSUPPORTED: 4,
  BREAKPOINT: 5,
  BAD_IMAGE: 6
});
export const stateFields = Object.freeze({
  PC: 0,
  STATUS: 1,
  STEPS: 2,
  LAST_PC: 3,
  LAST_OPCODE: 4,
  FAULT_ADDRESS: 5,
  IO_READS: 6,
  IO_WRITES: 7,
  DMA_COUNT: 8,
  PCM_COUNT: 9,
  TRACE_COUNT: 10,
  FEATURES: 11,
  BREAK_PC: 12,
  LAST_GROUP: 13,
  ACTIVE_GROUPS: 14,
  ROM_AUDIT_MASK: 15,
  X0: 16,
  X1: 17,
  R0: 18,
  R1: 19,
  Y0: 20,
  Y1: 21,
  MR0: 22,
  MR1: 23,
  SAR_VALUE: 24,
  EVENT_COUNT: 25
});
export const features = Object.freeze({
  SHORT_CALL_BANK: 1,
  STRICT_PERIPHERALS: 2,
  ALLOW_DSP: 4,
  TRACE_ENABLE: 8,
  SIGNED_BRANCH_XOR_OVERFLOW: 16,
  SAR_STUB: 32
});

export function createNativeCpu(options = {}) {
  return addon.createCpu(options);
}
