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

GitHub Actions tests and uploads the npm tarball for each build. To release the package version in `packages/engine/package.json`, push its matching tag such as `v0.1.0`. The workflow installs and tests the package first, then publishes that exact tarball to `latest`.

For a preview, run the workflow from the feature branch in GitHub Actions. The job uses a version such as `0.1.0-preview.12345.1` and publishes it with the `preview` dist-tag. Use `npm install @inkwing/engine@preview` for the newest preview or pin its full version for reproducible builds.

For an unpublished package, the maintainer with access to the `@inkwing` scope completes the initial publication. Set the npm Trusted Publisher to organization `talkingpen-inkwing`, repository `inkwing-engine`, workflow `publish.yml`, and allow direct publication. Start tag-based publishing with the next available version after this setup.
