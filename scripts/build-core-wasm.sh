#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/firmware
compiler="${WASM_CC:-clang}"
"$compiler" --target=wasm32-unknown-unknown -std=c99 -O2 -ffreestanding \
  -fno-builtin -nostdlib -Wall -Wextra -Werror \
  -Wl,--no-entry -Wl,--export-all -Wl,--export-memory -Wl,--export-table \
  -Wl,--growable-table -Wl,--initial-memory=16777216 -Wl,--max-memory=67108864 \
  -Wl,-z,stack-size=1048576 vm/s9ke/native/s9ke.c -o build/firmware/s9ke.wasm
PENLAB_WASM_COMPILER_USED="$("$compiler" --version)" python3 - <<'PY'
from pathlib import Path
import hashlib,json,os
root=Path('build/firmware')
template=json.loads(Path('vm/s9ke/templates/manifest.json').read_text())
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
template['core']={
 'file':'s9ke.wasm','bytes':(root/'s9ke.wasm').stat().st_size,
 'sha256':sha(root/'s9ke.wasm'),
 'patch':{
  'kind':'source-built-s9ke-interpreter',
  'scope':'Hardware-qualified instruction semantics include DMA2 N-1, JLT, OR/XOR/BSET AV, immediate SL 1/8 AV, scalar DM M2, bounded Do/Loop with adjacent rearm, and opt-in measured MAC/EMAC.',
  'dma2LengthEncoding':'N-1',
  'hostHookTable':'growable via linker option',
 },
 'build':{
  'script':'scripts/build-core-wasm.sh',
  'compilerReference':'WASI SDK 25 / clang 19.1.5-wasi-sdk',
  'compilerUsed':os.environ['PENLAB_WASM_COMPILER_USED'].splitlines()[0],
  'toolchainURL':'https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-25/wasi-sdk-25.0-x86_64-linux.tar.gz',
  'toolchainArchiveSha256':'52640dde13599bf127a95499e61d6d640256119456d1af8897ab6725bcf3d89c',
  'sources':{name:sha(Path('vm/s9ke/native')/name) for name in ['s9ke.c','s9ke.h','s9-loop-control.inc']},
 },
}
path=root/'manifest.json'
path.write_text(json.dumps(template,ensure_ascii=False,indent=2)+'\n')
print(json.dumps(template['core'],ensure_ascii=False,indent=2))
PY
