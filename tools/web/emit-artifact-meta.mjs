#!/usr/bin/env node
// Writes <out>/meta.json beside the web build's SDLLaunch.{js,wasm,data}: the descriptor the frontend that hosts the
// engine validates (target, glue ABI version, loader style, checksums, the fetched libraries). Run by SDLLaunch's
// POST_BUILD step once the loader is final (Source/SDLLaunch/CMakeLists.txt), so the checksums are of the files
// served. Node's standard library only.
//
//   node tools/web/emit-artifact-meta.mjs --out=<dir> --abi=<UE_ABI_VERSION> --emcc=<version> [--target=<id>]
//     [--dep-<label>=<spec>]...
// --target: the frontend target the artifact is for (default unreal2; XMP's build passes xmp).
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync, existsSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const args = Object.fromEntries(
  process.argv.slice(2).map((a) => { const i = a.indexOf('='); return [a.slice(2, i), a.slice(i + 1)]; })
);
const dir = args.out;
const here = dirname(fileURLToPath(import.meta.url));

// The commit at build time, not at configure time: a plain `cmake --build` after a commit stamps the new one.
const gitSha = (() => {
  try {
    return execFileSync('git', ['-C', here, 'rev-parse', '--short', 'HEAD'], {
      encoding: 'utf8',
      stdio: ['ignore', 'pipe', 'ignore'],
    }).trim();
  } catch {
    return 'unknown';
  }
})();
const builtAt = new Date().toISOString().replace(/\.\d+Z$/, 'Z');

const sha = (f) => existsSync(join(dir, f))
  ? 'sha256-' + createHash('sha256').update(readFileSync(join(dir, f))).digest('hex')
  : null;
const checksums = { wasm: sha('SDLLaunch.wasm'), js: sha('SDLLaunch.js') };
const data = sha('SDLLaunch.data');
if (data) checksums.data = data;

// Every fetched library as <repo>@<branch|tag> (cmake/ArtifactDeps.cmake), a GitHub URL shortened to owner/name; a
// local checkout stays `local:<path>`.
const depSpec = (v) => v.replace(/^https:\/\/github\.com\/([^/]+)\/([^/@]+?)(?:\.git)?(@.*)$/, '$1/$2$3');
const deps = Object.fromEntries(
  Object.entries(args).filter(([k]) => k.startsWith('dep-')).map(([k, v]) => [k.slice(4), depSpec(v)])
);

const meta = {
  targetId: args.target || 'unreal2',
  engineFamily: 'UE2',
  buildConfig: 'wasm-integrated',
  abiVersion: Number(args.abi),
  loaderStyle: 'global-module',
  provenance: { repo: 'engine-xmp', gitSha, builtAt },
  toolchain: { emscripten: args.emcc || 'unknown', ...deps },
  // What the link block of Source/SDLLaunch/CMakeLists.txt gives the page: a threaded artifact on WasmFS that
  // draws from its worker.
  buildFlags: [
    '-sASYNCIFY', '-sFULL_ES2', '-sALLOW_MEMORY_GROWTH', '-sFORCE_FILESYSTEM', '-sWASMFS',
    '-pthread', '-sPROXY_TO_PTHREAD', '-sOFFSCREENCANVAS_SUPPORT', '-sOFFSCREENCANVASES_TO_PTHREAD=#canvas',
  ],
  exports: { symbolContract: 1 },
  checksums,
};

writeFileSync(join(dir, 'meta.json'), JSON.stringify(meta, null, 2) + '\n');
console.log(`[meta] wrote ${join(dir, 'meta.json')} (abi ${meta.abiVersion})`);
