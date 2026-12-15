import { copyFile, mkdir } from 'node:fs/promises';

const source = new URL('../', import.meta.url);
const output = new URL('build/engine/', source);
const files = [
  ['packages/engine/package.json', 'package.json'],
  ['packages/engine/README.md', 'README.md'],
  ...['LICENSE', 'DISCLAIMER.md', 'THIRD_PARTY_NOTICES.md'].map(path => [path, path]),
  ...['s9ke.c', 's9ke.h', 's9-delay-accel.inc', 's9-v62-loop.inc'].map(name => {
    const path = 'vm/s9ke/native/' + name;
    return [path, path];
  }),
  ...['s9ke.wasm', 'manifest.json'].map(name => {
    const path = 'build/firmware/' + name;
    return [path, path];
  })
];

for (const [from, to] of files) {
  const destination = new URL(to, output);
  await mkdir(new URL('./', destination), { recursive: true });
  await copyFile(new URL(from, source), destination);
}
