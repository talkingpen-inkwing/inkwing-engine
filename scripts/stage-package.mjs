import { copyFile, mkdir, rm } from 'node:fs/promises';

const source = new URL('../', import.meta.url);
const output = new URL('build/engine/', source);
const files = [
  ['packages/engine/package.json', 'package.json'],
  ['packages/engine/README.md', 'README.md'],
  ...['LICENSE', 'DISCLAIMER.md', 'THIRD_PARTY_NOTICES.md'].map(path => [path, path]),
  ...['s9ke.c', 's9ke.h', 's9-loop-control.inc'].map(name => {
    const path = 'vm/s9ke/native/' + name;
    return [path, path];
  }),
  ['vm/s9ke/native/node-addon.c', 'vm/s9ke/native/node-addon.c'],
  ['scripts/build-native.mjs', 'scripts/build-native.mjs'],
  ...['s9ke.wasm', 'manifest.json'].map(name => {
    const path = 'build/firmware/' + name;
    return [path, path];
  })
];

await rm(new URL('vm/s9ke/native/', output), { recursive: true, force: true });
for (const [from, to] of files) {
  const destination = new URL(to, output);
  await mkdir(new URL('./', destination), { recursive: true });
  await copyFile(new URL(from, source), destination);
}
