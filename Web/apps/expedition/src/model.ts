// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import type {QuestObjective, TradeOffer, Resources} from '@vacuus/preact/game';

export const clothes = [
    {id: 'sunburst', label: 'Sunburst', icon: '../Basecamp/sunburst.svg'},
    {id: 'icebreaker', label: 'Icebreaker', icon: '../Basecamp/icebreaker.svg'},
    {id: 'afterglow', label: 'Afterglow', icon: '../Basecamp/afterglow.svg'},
];
export const scouts = [
    {id: 'lumi', name: 'Lumi', role: 'Pilot', bonus: 'Steadier aim'},
    {id: 'rio', name: 'Rio', role: 'Engineer', bonus: 'Extra cell'},
    {id: 'ivy', name: 'Ivy', role: 'Prospector', bonus: '+40 shards'},
];
export const routes = [
    {id: 'ridge', label: 'Amber Ridge', alt: 2280, distance: '1.6', x: 395, y: 339, level: 'Easy', suit: 0},
    {id: 'lake', label: 'Mirror Lake', alt: 3140, distance: '3.8', x: 757, y: 382, level: 'Moderate', suit: 2},
    {id: 'peak', label: 'Starfall Peak', alt: 4520, distance: '6.4', x: 1062, y: 156, level: 'Expert', suit: 1},
];
export const lights = ['Sunrise', 'Twilight', 'Polar night'];
export function forecast(route: number, light: number) {
    const n = route + light;
    return {
        icon: ['sun.svg', 'cloud.svg', '../Basecamp/weather.svg'][Math.min(2, Math.floor(n / 2))],
        summary: ['Clear skies', 'High clouds', 'Snow showers', 'Crosswinds', 'Whiteout'][n],
        temperature: '−' + (3 + route * 6 + light * 4) + '°C',
        wind: 8 + 7 * route + 6 * light + ' km/h',
        visibility: ['12 km view', '9 km view', '4 km view', '2 km view', '800 m view'][n],
    };
}

export const products: TradeOffer[] = [
    {
        id: 'rope',
        title: 'Climbing rope',
        icon: '../SummitOps/gear/rope.svg',
        detail: 'A spool of alpine cord for your signal rig.',
        cost: {shards: 60},
        grants: {rope: 1},
        action: 'Buy rope',
    },
    {
        id: 'cell',
        title: 'Power cell',
        icon: '../FieldKit/cell.svg',
        detail: 'One charge for a high-altitude beacon.',
        cost: {shards: 80},
        grants: {cell: 1},
        action: 'Buy cell',
    },
    {
        id: 'beacon',
        title: 'Trail beacon',
        icon: '../SummitOps/gear/headlamp.svg',
        detail: 'Lights a wider timing zone on your next trip.',
        cost: {rope: 1, cell: 1},
        grants: {beacon: 1},
        action: 'Craft beacon',
    },
];
export const capacities = {rope: 9, cell: 9, beacon: 3, shards: 999999};
export type Inventory = typeof capacities;
export type Progress = {
    leader: number;
    size: number;
    skins: number[];
    light: number;
    route: number;
    inventory: Inventory;
    trips: number;
    crafts: number;
    hits: number;
    best: number;
    claims: boolean[];
};
export const initial = (): Progress => ({
    leader: 0,
    size: 3,
    skins: [0, 1, 2],
    light: 0,
    route: 1,
    inventory: {shards: 420, rope: 1, cell: 0, beacon: 0},
    trips: 0,
    crafts: 0,
    hits: 0,
    best: 0,
    claims: [false, false, false],
});
export function wallet(next: Resources): Inventory {
    return {shards: next.shards, cell: next.cell, rope: next.rope, beacon: next.beacon};
}
export function party(p: Progress) {
    return {leader: p.leader, size: p.size, slot0: p.skins[0], slot1: p.skins[1], slot2: p.skins[2]};
}
export function style(p: Progress, selection: number) {
    return {...p, skins: p.skins.map((v, i) => (i === p.leader ? selection : v))};
}
export const prizes = [110, 150, 240];
export function quests(p: Progress): QuestObjective[] {
    return [
        {id: 'forge', title: 'Craft a beacon', value: p.crafts, goal: 1},
        {id: 'reach', title: 'Complete a crossing', value: p.trips, goal: 1},
        {id: 'signal', title: 'Hit three timing zones', value: p.hits, goal: 3},
    ].map(({id, title, value, goal}, i) => ({
        id,
        title,
        current: Math.min(goal, value),
        goal,
        claimed: p.claims[i],
        reward: '+' + prizes[i] + ' shards',
    }));
}
export function claim(p: Progress, id: string): Progress {
    const goals = quests(p);
    const i = goals.findIndex((q) => q.id === id);
    if (i < 0 || goals[i].claimed || goals[i].current < goals[i].goal) return p;
    return {
        ...p,
        claims: p.claims.map((v, n) => n === i || v),
        inventory: {...p.inventory, shards: Math.min(capacities.shards, p.inventory.shards + prizes[i])},
    };
}

export type Flight = {elapsed: number; marks: number[]};
export const gateMs = 3000;
export const travelMs = gateMs * 3;
export const takeOff = (): Flight => ({elapsed: 0, marks: [0, 0, 0]});
export function timing(p: Progress, f: Flight) {
    const gate = Math.min(2, Math.floor(f.elapsed / gateMs));
    const aim = [0.35, 0.67, 0.47][gate];
    const phase = (f.elapsed / gateMs) % 1;
    const sweep = phase * 2;
    const needle = sweep > 1 ? 2 - sweep : sweep;
    const width =
        0.19 -
        0.025 * p.route -
        0.015 * p.light +
        0.025 * (p.size - 1) +
        (p.leader === 0 ? 0.025 : 0) +
        (p.skins[p.leader] === routes[p.route].suit ? 0.045 : 0) +
        (p.inventory.beacon ? 0.12 : 0);
    return {gate, aim, needle, width, hit: Math.abs(needle - aim) <= width / 2};
}
export function boost(p: Progress, f: Flight): Flight {
    const {gate, hit} = timing(p, f);
    if (f.elapsed >= travelMs || f.marks[gate]) return f;
    return {...f, marks: f.marks.map((m, i) => (i === gate ? (hit ? 1 : -1) : m))};
}
export function finish(p: Progress, flight: Flight) {
    if (flight.elapsed < travelMs) throw new Error('Trip is still in progress');
    const hits = flight.marks.filter((m) => m === 1).length;
    const gain = 80 + hits * 55 + 45 * p.route + 25 * p.light + (p.leader === 2 ? 40 : 0);
    const score = 1000 + hits * 500 + 200 * p.route + 100 * p.light;
    const inventory = {
        ...p.inventory,
        beacon: Math.max(0, p.inventory.beacon - 1),
        cell: Math.min(capacities.cell, p.inventory.cell + (p.leader === 1 ? 1 : 0)),
        shards: Math.min(capacities.shards, p.inventory.shards + gain),
    };
    const next = {
        ...p,
        trips: Math.min(99999, p.trips + 1),
        hits: Math.min(299997, p.hits + hits),
        best: Math.max(p.best, score),
        inventory,
    };
    return {
        next,
        gain: inventory.shards - p.inventory.shards,
        hits,
        score,
        record: score > p.best,
        cells: inventory.cell - p.inventory.cell,
    };
}

export const encode = (p: Progress) => JSON.stringify({version: 1, progress: p});
function whole(v: number, max: number) {
    return Number.isSafeInteger(v) && v >= 0 && v <= max;
}
export function decode(text: string): Progress | null {
    if (!text || text.length > 2048) return null;
    try {
        const {version, progress: p} = JSON.parse(text);
        if (
            version !== 1 ||
            !p ||
            !whole(p.size, 3) ||
            !p.size ||
            !whole(p.leader, p.size - 1) ||
            !whole(p.light, 2) ||
            !whole(p.route, 2) ||
            !whole(p.trips, 99999) ||
            !whole(p.crafts, 99999) ||
            !whole(p.hits, p.trips * 3) ||
            !whole(p.best, 3100) ||
            !Array.isArray(p.skins) ||
            p.skins.length !== 3 ||
            !p.skins.every((n: number) => whole(n, 2)) ||
            !Array.isArray(p.claims) ||
            p.claims.length !== 3 ||
            !p.claims.every((v: unknown) => typeof v === 'boolean') ||
            !p.inventory ||
            !Object.entries(capacities).every(([k, n]) => whole(p.inventory[k], n))
        )
            return null;
        if (quests(p).some((q) => q.claimed && q.current < q.goal)) return null;
        return {
            leader: p.leader,
            size: p.size,
            skins: p.skins,
            light: p.light,
            route: p.route,
            inventory: wallet(p.inventory),
            trips: p.trips,
            crafts: p.crafts,
            hits: p.hits,
            best: p.best,
            claims: p.claims,
        };
    } catch {
        return null;
    }
}

export type Options = {motion: boolean; volume: number; haptics: boolean; contrast: boolean; vsync: boolean; fps: number};
export const defaults: Options = {motion: true, volume: 70, haptics: true, contrast: false, vsync: true, fps: 60};
export function settingsReply(data: string) {
    try {
        const {ok, pending, motion, volume, haptics, contrast, vsync, fps} = JSON.parse(data);
        if (
            ![ok, pending, motion, haptics, contrast, vsync].every((b) => typeof b === 'boolean') ||
            !Number.isFinite(volume) ||
            volume < 0 ||
            volume > 100 ||
            !Number.isFinite(fps) ||
            fps < 0 ||
            fps > 1000
        )
            return null;
        return {ok, pending, options: {motion, haptics, contrast, vsync, fps, volume: Math.round(volume)} as Options};
    } catch {
        return null;
    }
}
