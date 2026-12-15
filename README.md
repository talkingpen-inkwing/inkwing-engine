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

The test packs the modules into `build/inkwing-engine-<version>.tgz`, installs them into a fresh Node project, and runs machine instructions using the installed WASM.

The source tree is preparing a chip-only `0.2` preview while the integration branch remains versioned `0.1.0`. See the packaged README's migration section for caller-owned ROM identity, explicit HLE parameters, and native API changes. Existing stable consumers should remain pinned to `0.1.0` until they adopt that contract.

## Publish

GitHub Actions tests and uploads the npm tarball for each build. To release the package version in `packages/engine/package.json`, push its matching tag such as `v0.2.0`. The workflow installs and tests the package first, then publishes that exact tarball to `latest`.

For a preview, push a tag such as `v0.2.0-preview.1` on the feature-branch commit, or run the workflow manually from that branch. A manual run uses a version such as `0.2.0-preview.12345.1`. Both publish with the `preview` dist-tag. Use `npm install @inkwing/engine@preview` for the newest preview or pin its full version for reproducible builds.

For an unpublished package, a maintainer with publishing access in the `@inkwing` scope can bootstrap from GitHub Actions by setting the temporary repository secret `NPM_BOOTSTRAP_TOKEN` to an npm token authorized to publish the package. Run the preview workflow or push the initial version tag to create the package. Then set the npm Trusted Publisher to organization `talkingpen-inkwing`, repository `inkwing-engine`, workflow `publish.yml`, and allow direct publication. Remove the bootstrap secret after the Trusted Publisher is configured and use the next available version. The public npm package can be published from a private GitHub repository. npm omits provenance attestations when the source repository is private.
