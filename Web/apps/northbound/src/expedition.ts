// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
export const gear = [
    { id: 'compass', name: 'STORM COMPASS', range: 2, speed: -1, kg: 8 },
    { id: 'cell', name: 'POWER CELL', range: -2, speed: 3, kg: 12 },
    { id: 'crystal', name: 'FROST SHARD', range: 1, speed: 1, kg: 9 },
    { id: 'map', name: 'RIDGE MAP', range: 3, speed: -2, kg: 7 },
    { id: 'flask', name: 'HEAT FLASK', range: -1, speed: 2, kg: 10 },
    { id: 'radio', name: 'RELAY RADIO', range: 2, speed: 0, kg: 11 },
];

const reel = [0, 1, 3, 4, 5, 2];
const gates = [.59, .38, .72];
const finishHold = 2.8;
export const clamp = (x: number) => Math.min(1, Math.max(0, x));

export class Expedition {
    auto = false;
    phase: 'kit' | 'ride' | 'finish' = 'kit';
    selected = 0;
    previous = 0;
    now = 0;
    entered = 0;
    changed = 0;
    pressed = -10;
    hit = false;
    hits = 0;
    lastGate = -1;
    private launched = 0;
    private boost = 0;

    get item() { return gear[this.selected]; }
    get shortcut() { return this.item.range > 0; }
    get age() { return this.now - this.entered; }
    get duration() { return (this.shortcut ? 7.2 : 8.6) - this.item.speed * .34; }
    get progress() { return clamp((this.now - this.launched - .9 + this.boost) / this.duration); }
    get gate() { return Math.min(2, Math.floor(this.progress * 3)); }
    get marker() { return this.progress * 3 - this.gate; }
    get target() { return gates[this.gate]; }
    get radius() { return .105 + this.item.range * .018; }
    get inZone() { return Math.abs(this.marker - this.target) <= this.radius; }
    get transition() {
        if (!this.auto) return null;
        if (this.phase === 'finish' && this.age > finishHold - .32) return (this.age - finishHold) / .32;
        if (this.phase === 'kit' && this.entered > 0 && this.age < .32) return this.age / .32;
        return null;
    }
    get seconds() { return this.duration - this.boost; }

    select(index: number) {
        if (this.phase !== 'kit') return;
        this.previous = this.selected;
        this.selected = (index + gear.length) % gear.length;
        this.changed = this.now;
    }

    reset(auto: boolean) {
        this.entered = this.now;
        this.phase = 'kit';
        this.auto = auto;
        this.hits = this.boost = 0;
        this.lastGate = -1;
        this.pressed = -10;
        this.select(auto ? reel[0] : this.selected);
        this.previous = this.selected;
    }

    act() {
        if (this.phase === 'finish') {
            this.reset(false);
        } else if (this.phase === 'kit') {
            this.phase = 'ride';
            this.launched = this.entered = this.now;
        } else if (this.age >= .9 && this.lastGate !== this.gate) {
            this.lastGate = this.gate;
            this.pressed = this.now;
            this.hit = this.inZone;
            if (this.hit) this.hits++;
        }
    }

    advance(dt: number) {
        this.now += dt;
        if (this.phase === 'kit' && this.auto) {
            const step = Math.max(0, Math.floor((this.age - 1) / 1.04));
            if (step >= reel.length) this.act();
            else if (this.selected !== reel[step]) this.select(reel[step]);
        } else if (this.phase === 'ride') {
            // Ramp each gain over a quarter of a second so the car stays on its cable.
            this.boost = Math.min(this.boost + dt * 1.2, this.hits * .30);
            if (this.auto && this.marker >= this.target && this.inZone) this.act();
            if (this.progress >= 1) {
                this.phase = 'finish';
                this.entered = this.now;
            }
        } else if (this.phase === 'finish' && this.auto && this.age >= finishHold) {
            this.reset(true);
        }
    }
}
