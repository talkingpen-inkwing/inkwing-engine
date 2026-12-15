# Inkwing Engine

Node.js and browser modules for running the Inkwing S9KE CPU and using the SN95303 ROM service interfaces.

```js
import { createCore } from '@inkwing/engine';

const core = await createCore();
core.s9_reset(0x4000);
```

The package includes the portable CPU WASM, C interpreter sources for hosts that build with their own extension, the S9KE encoder, and the shared ROM service implementations. Board adapters supply peripherals and firmware profiles. The full compiler, teaching site, and hardware references live in the [Core project](https://github.com/talkingpen-inkwing/inkwing-core).

Node.js loads the WASM from the installed package. A browser build serves the package modules and `build/firmware/` assets at their original relative paths.
