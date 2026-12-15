# Inkwing Engine

Node.js and browser modules for running the Inkwing S9KE CPU and using the SN95303 ROM service interfaces.

```js
import { createCore } from '@inkwing/engine';

const core = await createCore();
core.s9_reset(0x4000);
```

The package includes the portable CPU WASM, C interpreter sources for hosts that build with their own extension, the S9KE encoder, and the shared ROM service implementations. Board adapters supply peripherals and firmware profiles. The full compiler, teaching site, and hardware references live in the [Core project](https://github.com/talkingpen-inkwing/inkwing-core).

A browser build serves the package modules and `build/firmware/` assets at their original relative paths.

## Node native CPU

Node owners can opt into the synchronous native backend. It copies caller-provided images into the C core and permits one live CPU per process because the current C implementation owns global state.

```js
import { createNativeCpu, spaces } from '@inkwing/engine/node-cpu';

const cpu = createNativeCpu({ spi, romLow, romHigh, entry, hooks });
cpu.loadPram(programStart, words);
const { executed, status } = cpu.run(1000);
const value = cpu.read(spaces.RAM, address);
cpu.close();
```

Native installation is optional so `--ignore-scripts` and hosts without a native compiler retain the existing WASM API. Run `node scripts/build-native.mjs` in the installed package to build the addon explicitly.

Hooks run synchronously while the CPU owns its execution lock. They must not call CPU methods; reentrant calls throw. Device HLE that needs nested RAM access requires a separate safe memory seam, and full-system device parity is outside this backend's scope.

## 0.2 preview migration

The chip-only boundary no longer embeds a particular ROM image's filenames, hashes, or profile id. `sn95303Rom` retains bank sizes and word-address ranges; applications that load firmware must attach and validate their own identity data:

```js
const firmware = {
  ...sn95303Rom,
  id: applicationProfile.id,
  low: { ...sn95303Rom.low, file: applicationProfile.low.file, sha256: applicationProfile.low.sha256 },
  high: { ...sn95303Rom.high, file: applicationProfile.high.file, sha256: applicationProfile.high.sha256 }
};
```

The preview also removes the analysis-only `albituzkaAliases` export and the exact-firmware delay accelerator APIs/native include. Generic Do/Loop instruction state remains available as `s9_loop_guard_irq` and `s9-loop-control.inc`. `createOriginalOpticalHle` now requires an explicit `compatiblePeer` policy and, when enabled, a caller-owned `repeatWakeCaller`; `encodeRecordingWav` requires an explicit `skipSamples`. Stable `0.1.0` consumers can remain pinned until they migrate.
