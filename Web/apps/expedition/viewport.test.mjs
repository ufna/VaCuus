// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import {test} from 'node:test';
import {strict as assert} from 'node:assert';
import {mkdtempSync, rmSync, existsSync, readFileSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {spawnSync} from 'node:child_process';

const root = resolve(import.meta.dirname, '../../..');
const binary =
    process.env.VACUUS_PREVIEW_CLI ??
    join(root, 'Intermediate/Preview', process.platform === 'win32' ? 'vacuus.exe' : 'vacuus');
const sizes = ['880x495', '1600x900', '2560x1080'];
const skip = !process.env.VACUUS_PREVIEW_CLI && !existsSync(binary) && 'Standalone Preview required';
function preview(app, size, steps) {
    const dir = mkdtempSync(join(tmpdir(), 'expedition-'));
    try {
        const input = join(dir, 'input.json');
        writeFileSync(input, JSON.stringify(steps));
        const args = [
            'preview',
            join(root, 'Content/DevUI', app + '.rml'),
            '--size',
            size,
            '--strict',
            '--a11y',
            '--scenario',
            input,
            '--out',
            join(dir, 'result.png'),
        ];
        const run = spawnSync(binary, args, {encoding: 'utf8', timeout: 45000});
        assert.equal(run.status, 0, String(run.error ?? '') + run.stderr + run.stdout.slice(-3500));
        return JSON.parse(readFileSync(join(dir, 'result.json'), 'utf8')).elements;
    } finally {
        rmSync(dir, {recursive: true, force: true});
    }
}

// At 2x, these two marker drags stay clear of both camera clamps.
// Drag length is the vector from the centre of the map to the marker.
// The marker must end up twice as far from the centre in local units.
for (const [app, map, marker, open] of [
    ['Basecamp/camp', 'trail', 'trail-peak', [{wait: 8}, {click: 'map'}, {wait: 24}]],
    ['SummitOps/ops', 'atlas', 'atlas-lake', [{wait: 8}]],
]) {
    for (const size of sizes)
        test(app + ' drag at ' + size, {skip}, () => {
            const ready = [...open, {click: map + '-in'}, {wait: 42}];
            function offset(steps) {
                const elements = preview(app, size, steps);
                const pin = elements.find((el) => el.id === marker);
                const frame = elements.find((el) => el.id === map);
                assert.ok(pin?.visible && frame?.visible, 'dragged past viewport');
                return [
                    pin.x + pin.width / 2 - frame.x - frame.width / 2,
                    pin.y + pin.height / 2 - frame.y - frame.height / 2,
                ];
            }
            const start = offset(ready);
            const end = offset([...ready, {drag: {from: map, to: marker}}, {wait: 12}]);
            for (let i = 0; i < 2; i++)
                assert.ok(
                    Math.abs(end[i] - 2 * start[i]) < 3,
                    'Pointer projected twice? Expected ' + 2 * start[i] + 'px, observed ' + end[i] + 'px'
                );
        });
}

for (const size of sizes)
    test('Basecamp wheel and Expedition momentum at ' + size, {skip}, () => {
        preview('Basecamp/camp', size, JSON.parse(readFileSync(join(root, 'Web/apps/basecamp/wheel.json'), 'utf8')));
        preview(
            'Expedition/expedition',
            size,
            JSON.parse(readFileSync(join(import.meta.dirname, 'gestures.json'), 'utf8'))
        );
    });
