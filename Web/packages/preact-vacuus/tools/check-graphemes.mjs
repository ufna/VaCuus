// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
// node tools/check-graphemes.mjs <path to UCD auxiliary/GraphemeBreakTest.txt>
import { readFileSync } from 'node:fs';
import { strict as assert } from 'node:assert';
import { buildSync } from 'esbuild';
import { fileURLToPath } from 'node:url';

const [bundle] = buildSync({
    entryPoints: [fileURLToPath(new URL('../src/graphemes.ts', import.meta.url))],
    bundle: true, write: false, format: 'esm', target: 'es2020',
}).outputFiles;
const { graphemeEnds } = await import('data:text/javascript;base64,' + Buffer.from(bundle.contents).toString('base64'));
const source = readFileSync(process.argv[2], 'utf8');
assert.match(source.split('\n')[0], /GraphemeBreakTest-17\.0\.0/);
let count = 0;
for (const line of source.split('\n')) {
    if (!line.startsWith('÷')) continue;
    const offsets = [];
    let text = '';
    for (const token of line.split('#')[0].trim().split(/\s+/)) {
        if (token === '÷') {
            if (text) offsets.push(text.length);
        } else if (token !== '×') text += String.fromCodePoint(parseInt(token, 16));
    }
    assert.deepEqual(graphemeEnds(text), offsets, line);
    count++;
}
assert.ok(count > 700);
console.log(count + ' Unicode grapheme cases passed.');
