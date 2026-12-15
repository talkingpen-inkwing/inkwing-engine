# Inkwing Engine

Shared S9KE runtime for [Inkwing Core](https://github.com/talkingpen-inkwing/inkwing-core) and Inkwing VM Studio.

The npm package `@inkwing/engine` provides the S9KE instruction encoder, CPU WASM, native interpreter sources and reusable SN95303 ROM service code. Its source was extracted from Inkwing Core's public baseline. Core maintains the higher-level compiler and instruction references. Studio owns the board adapters, firmware profiles, device simulation and UI.

## Build and verify

Use Node.js 22.18 or later and a Clang toolchain that can link wasm32. `WASM_CC` selects the compiler.

```sh
npm ci
npm run check
npm test
```

The test packs the modules into `build/inkwing-engine-0.1.0.tgz`, installs them into a fresh Node project, and runs machine instructions using the installed WASM.

## Publish

GitHub Actions tests and uploads the npm tarball for each build. A version tag such as `v0.1.0` publishes the tested tarball to npmjs.org once npm authorizes the workflow.

For an unpublished package, the maintainer with access to the `@inkwing` scope completes the initial publication. Set the npm Trusted Publisher to organization `talkingpen-inkwing`, repository `inkwing-engine`, workflow `publish.yml`, and allow direct publication. Start tag-based publishing with the next available version after this setup.
