// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { strict as assert } from 'node:assert';
import { test } from 'node:test';
import { Expedition, gear } from './src/expedition.ts';

test('a longer route narrows the boost window and the pack wraps in both directions', () => {
    const run = new Expedition();
    const radius = run.radius;
    run.select(-1);
    assert.equal(run.item.id, 'radio');
    run.select(gear.length + 1);
    assert.equal(run.item.id, 'cell');
    assert.equal(run.shortcut, false);
    assert.ok(run.radius < radius);
});

test('each gate accepts only one attempt and each successful boost saves 0.30 seconds', () => {
    for (let i = 0; i < gear.length; i++) {
        const run = new Expedition();
        run.select(i);
        run.act();
        run.select(i + 1);
        assert.equal(run.selected, i);
        run.act();
        assert.equal(run.lastGate, -1);
        for (let frame = 0; frame < 600 && run.phase === 'ride'; frame++) {
            run.advance(1/60);
            if (run.phase === 'ride' && (run.gate === 1 || run.inZone)) run.act();
        }
        assert.equal(run.phase, 'finish');
        assert.equal(run.hits, 2);
        assert.equal(run.seconds, run.duration - .6);
        run.act();
        assert.equal(run.phase, 'kit');
        assert.equal(run.selected, i);
        assert.equal(run.hits, 0);
    }
});

test('the showcase loops at independent refresh rates and manual mode stays put', () => {
    for (const fps of [15, 30, 60, 144]) {
        const run = new Expedition();
        run.reset(true);
        for (let i = 0; i < fps * 15; i++) run.advance(1/fps);
        assert.equal(run.phase, 'finish');
        assert.equal(run.hits, 3);
        for (let i = 0; i < fps * 3; i++) run.advance(1/fps);
        assert.equal(run.phase, 'kit');
        run.reset(false);
        for (let i = 0; i < fps * 11; i++) run.advance(1/fps);
        assert.equal(run.phase, 'kit');
        assert.equal(run.selected, 0);
    }
});
