// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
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
            ...(size === '390x844' ? ['--layout'] : []),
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

// The selected peak is right of the overview centre. At 2x the map's
// right edge clamps the camera at world x=960, leaving the pin 153px
// right of centre (102 world units at 1.5px/unit). A drag of that same
// distance should keep the new position until the next explicit selection.
for (const size of sizes)
    test('Expedition zoom tracks the peak, then releases the camera for panning at ' + size, {skip}, () => {
        const ready = [
            {wait: 5},
            {click: 'prepare'},
            {wait: 24},
            {click: 'tab-chart'},
            {wait: 24},
            {click: 'map-peak'},
            {click: 'map-in'},
            {click: 'weather-change'},
        ];
        function offset(...steps) {
            const elements = preview('Expedition/expedition', size, [...ready, ...steps]);
            const map = elements.find((el) => el.id === 'map');
            const pin = elements.find((el) => el.id === 'map-peak');
            assert.ok(pin?.visible && map?.visible, 'Starfall Peak disappeared');
            assert.ok(pin.x >= map.x && pin.x + pin.width <= map.x + map.width);
            assert.ok(pin.y >= map.y && pin.y + pin.height <= map.y + map.height);
            return ((pin.x + pin.width / 2 - map.x - map.width / 2) * 960) / map.width;
        }
        const mid = offset({wait: 12});
        const end = offset({wait: 32});
        const drag = offset({wait: 32}, {drag: {from: 'map', to: 'map-peak'}}, {wait: 32});
        assert.ok(mid > 180 && mid < 298, 'Expected a smooth intermediate zoom, got ' + mid);
        assert.ok(Math.abs(end - 153) < 2, 'Expected a clamped peak at 2x, got ' + end);
        assert.ok(Math.abs(drag - 2 * end) < 3, 'Manual pan was lost, got ' + drag);
    });

test('Expedition switches tabs immediately without obscuring the new scene', {skip}, () => {
    const steps = [{wait: 5}, {click: 'prepare'}, {wait: 24}, {click: 'tab-chart'}, {wait: 3}];
    const elements = preview('Expedition/expedition', '1600x900', steps);
    assert.ok(!elements.some((el) => ['wipe', 'journey-curtain'].includes(el.id)), 'Full-screen transition mounted');
    assert.ok(elements.some((el) => el.id === 'map' && el.visible), 'Map not ready');
    assert.ok(elements.some((el) => el.id === 'demo-credit' && el.visible), 'Demo label disappeared');
});

const camp = [{wait: 6}, {click: 'prepare'}, {wait: 20}];
for (const size of [...sizes, '390x844'])
    test('Expedition volume supports dragging, D-pad adjustment and rollback at ' + size, {skip}, () => {
        const steps = JSON.parse(readFileSync(join(import.meta.dirname, 'settings.json'), 'utf8'));
        const elements = preview('Expedition/expedition', size, steps);
        const slider = elements.find((el) => el.id === 'volume');
        const row = elements.find((el) => el.id === 'volume-row');
        assert.ok(slider?.visible && row?.visible);
        assert.ok(slider.width > row.width / 2, 'The track collapsed to the default input width');
    });

for (const [control, steps] of [
    ['prepare', [{wait: 8}]],
    ['launch', camp],
    ['boost', [...camp, {click: 'launch'}, {wait: 80}]],
    ['retry', [...camp, {click: 'launch'}, {wait: 680}]],
    ...Object.entries({
        chart: 'map',
        shop: 'shop-cell',
        journal: 'journal-saves',
        saves: 'logs-0-write',
        options: 'motion',
    }).map(([tab, id]) => [id, [...camp, {click: 'tab-' + tab}, {wait: 20}]]),
])
    test('Expedition portrait keeps ' + control + ' clear of the credits', {skip}, () => {
        const elements = preview('Expedition/expedition', '390x844', steps);
        const credit = elements.find((el) => el.id === 'demo-credit');
        const target = elements.find((el) => el.id === control);
        assert.ok(credit?.visible && credit.y + credit.height <= 844);
        assert.ok(target?.visible && target.y + target.height <= credit.y);
        assert.ok(target.x >= 0 && target.x + target.width <= 390);
    });
