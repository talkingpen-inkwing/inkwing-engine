import { execFileSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { mkdir } from 'node:fs/promises';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

async function build() {
  const root = fileURLToPath(new URL('../', import.meta.url));
  const target = `${process.platform}-${process.arch}`;
  const output = resolve(root, 'build/native', target, 's9ke.node');
  const native = resolve(root, 'vm/s9ke/native');

  const prefixes = [
    process.env.npm_config_nodedir,
    process.config.variables.node_prefix,
    resolve(dirname(process.execPath), '..'),
    '/usr/local',
    '/opt/homebrew',
    '/usr'
  ].filter(Boolean);
  const include = prefixes
    .map(prefix => resolve(prefix, 'include/node'))
    .find(path => existsSync(resolve(path, 'node_api.h')));

  if (!include) {
    throw new Error('Unable to find Node.js headers; set npm_config_nodedir to a Node.js prefix');
  }

  const compiler = process.env.NATIVE_CC || process.env.CC || 'cc';
  const args = [
    '-std=c11',
    '-O2',
    '-Wall',
    '-Wextra',
    '-Werror',
    '-pthread',
    '-DNAPI_VERSION=8',
    `-I${include}`,
    `-I${native}`,
    resolve(native, 'node-addon.c'),
    resolve(native, 's9ke.c')
  ];

  if (process.platform === 'darwin') {
    args.push('-bundle', '-undefined', 'dynamic_lookup', '-arch', process.arch === 'x64' ? 'x86_64' : 'arm64');
  } else if (process.platform === 'linux') {
    args.push('-shared', '-fPIC');
  } else {
    throw new Error(`Native CPU builds are not configured for ${process.platform}`);
  }

  args.push('-o', output);
  await mkdir(dirname(output), { recursive: true });
  execFileSync(compiler, args, { cwd: root, stdio: 'inherit' });
  console.log(`Built ${output}`);
}

try {
  await build();
} catch (error) {
  if (!process.argv.includes('--optional')) throw error;
  console.warn(`Skipping optional native CPU build: ${error.message}`);
}
