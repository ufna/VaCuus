// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import {test} from 'node:test';
import {strict as assert} from 'node:assert';
import {buildSync} from 'esbuild';
import {join} from 'node:path';

const code = buildSync({entryPoints: [join(import.meta.dirname, 'src/model.ts')], format: 'cjs', write: false})
    .outputFiles[0].text;
const model = {};
new Function('module', code)(model);
const {
    boost,
    claim,
    decode,
    defaults,
    encode,
    finish,
    forecast,
    gateMs,
    initial,
    lights,
    party,
    quests,
    routes,
    settingsReply,
    style,
    takeOff,
    timing,
    travelMs,
} = model.exports;

test('a crossing accepts one attempt per gate, consumes one beacon and records only completed trips', () => {
    const p = initial();
    p.inventory.beacon = 2;
    let run = takeOff();
    assert.throws(() => finish(p, run), /in progress/);
    for (const [gate, offset] of [525, 1005, 705].entries()) {
        run = boost(p, {...run, elapsed: gate * gateMs + offset});
        assert.equal(run.marks[gate], 1);
        const duplicate = {...run, elapsed: gate * gateMs + 1};
        assert.equal(boost(p, duplicate), duplicate);
    }
    run.elapsed = travelMs;
    assert.equal(boost(p, run), run);
    const {next, hits, score, gain} = finish(p, run);
    assert.deepEqual([next.trips, hits, next.hits, score, next.best, gain], [1, 3, 3, 2700, 2700, 290]);
    assert.deepEqual(next.inventory, {rope: 1, beacon: 1, shards: 710, cell: 0});
    assert.equal(p.trips, 0);
    assert.equal(p.inventory.beacon, 2);
    const missed = boost(next, takeOff());
    assert.equal(missed.marks[0], -1);
    const again = finish(next, {...missed, elapsed: travelMs});
    assert.equal(again.next.best, next.best);
    assert.equal(again.hits, 0);
    assert.equal(again.record, false);
    assert.equal(again.next.hits, 3);
});

test('outfits belong to individual scouts, with leader, weather and supply effects in every route', () => {
    const start = initial();
    const p = style({...start, leader: 1}, 2);
    assert.deepEqual(party(p), {leader: 1, slot0: 0, slot1: 2, slot2: 2, size: 3});
    assert.deepEqual(start.skins, [0, 1, 2]);
    for (const route of routes.keys())
        for (const light of lights.keys()) {
            const q = {...p, route, light};
            assert.ok(forecast(route, light).summary);
            const width = (v) => timing(v, takeOff()).width;
            assert.ok(width(q) > width({...q, size: 2}));
            assert.ok(width({...q, inventory: {...q.inventory, beacon: 1}}) > width(q));
            assert.ok(width(style(q, routes[route].suit)) > width(style(q, (routes[route].suit + 1) % 3)));
            const perfect = {marks: [1, 1, 1], elapsed: travelMs};
            const engineer = finish(q, perfect);
            const explorer = finish({...q, leader: 2}, perfect);
            assert.equal(engineer.cells, 1);
            assert.equal(explorer.cells, 0);
            assert.equal(explorer.gain, engineer.gain + 40);
            assert.deepEqual(decode(encode(engineer.next)), engineer.next);
        }
});

test('claim is idempotent and never pays unknown or incomplete objectives', () => {
    const p = initial();
    assert.equal(claim(p, 'missing'), p);
    for (const q of quests(p)) assert.equal(claim(p, q.id), p);
    const made = {...p, crafts: 1};
    const paid = claim(made, 'forge');
    assert.equal(paid.inventory.shards, 530);
    assert.equal(made.inventory.shards, 420);
    assert.equal(claim(paid, 'forge'), paid);
    assert.deepEqual(decode(encode(paid)), paid);
});

test('save decoder rejects corrupt, oversized, incompatible and inconsistent data', () => {
    const p = initial();
    assert.deepEqual(decode(encode(p)), p);
    for (const body of [
        '',
        'not json',
        'false',
        'null',
        '{}',
        encode(p) + ' '.repeat(2100),
        JSON.stringify({version: 2, progress: p}),
    ])
        assert.equal(decode(body), null);
    const invalid = [
        {leader: 2, size: 2},
        {size: 0},
        {light: 1.5},
        {route: 3},
        {trips: 1, hits: 4},
        {hits: -1},
        {trips: 100000},
        {inventory: null},
        {inventory: {...p.inventory, cell: -1}},
        {inventory: {...p.inventory, beacon: 4}},
        {inventory: {...p.inventory, rope: '1'}},
        {skins: [0, 1, 3]},
        {skins: [1, 2]},
        {claims: [false, false, true]},
        {best: 3101},
        {claims: [false, false, 0]},
        {claims: []},
    ];
    for (const patch of invalid) assert.equal(decode(encode({...p, ...patch})), null, JSON.stringify(patch));
});

test('native settings replies accept custom frame caps and require explicit booleans', () => {
    const data = {...defaults, ok: true, pending: false};
    for (const fps of [0, 30, 72, 144, 240, 1000])
        assert.equal(settingsReply(JSON.stringify({...data, fps})).options.fps, fps);
    for (const patch of [
        {fps: -1},
        {fps: 1001},
        {volume: 101},
        {volume: '50'},
        {ok: undefined},
        {pending: 1},
        {haptics: 0},
    ])
        assert.equal(settingsReply(JSON.stringify({...data, ...patch})), null);
    assert.equal(settingsReply('bad'), null);
});
