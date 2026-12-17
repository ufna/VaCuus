// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import {h, useLayoutEffect, useRef, useState} from '@vacuus/preact';
import {
    cue,
    FocusGroup,
    InputPrompt,
    MomentumRail,
    PartyRoster,
    QuestBoard,
    RouteConditions,
    SaveSlots,
    Spring,
    TacticalMap,
    TradePanel,
    mapProjection,
    usePlayerPreferences,
    type FocusLinks,
    type MapCamera,
} from '@vacuus/preact/game';
import {
    capacities,
    claim,
    clothes,
    forecast,
    lights,
    party,
    products,
    quests,
    routes,
    scouts,
    style,
    wallet,
    type Options,
    type Progress,
} from './model';
import type {Bridge} from './bridge';

export type Page = 'menu' | 'crew' | 'shop' | 'chart' | 'journal' | 'saves' | 'options' | 'flight' | 'results';
export type View = {
    page: Page;
    p: Progress;
    set: (updater: (previous: Progress) => Progress) => void;
    go: (page: Page) => void;
    host: Bridge;
};

const tabs: [Page, string][] = [
    ['crew', 'Crew'],
    ['chart', 'Map'],
    ['shop', 'Market'],
    ['journal', 'Quests'],
    ['saves', 'Saves'],
    ['options', 'Settings'],
];
const nav = tabs.map(([key]) => 'tab-' + key);

function Crest() {
    return <svg class="crest" src="../Northbound/crest.svg" aria-hidden="true" />;
}

function LiveTeam({angle, names}: {angle: number; names: string}) {
    const sent = useRef(0);
    useLayoutEffect(() => {
        const yaw = sent.current - angle;
        if (yaw && vacuus.emit('inspect', {yaw, pitch: 0, spin: 0})) sent.current = angle;
    }, [angle]);
    return <img id="team" src="unreal://expedition-team" vacuus-measure="91" alt={names} />;
}

function Squad({p, live, controls = false}: {p: Progress; live: boolean; controls?: boolean}) {
    const [turn, rotate] = useState(0);
    const start = useRef<number | null>(null);
    const mesh = !live && !!(vacuus as VaCuusHost & {meshTurntable?: boolean}).meshTurntable;
    const positions = [p.leader, ...p.skins.map((_, i) => i).filter((i) => i < p.size && i !== p.leader)];
    const {leader, slot0, slot1, slot2, size} = party(p);
    useLayoutEffect(() => {
        if (live) vacuus.emit('party', {leader, slot0, slot1, slot2, size});
    }, [live, leader, slot0, slot1, slot2, size]);
    useLayoutEffect(() => {
        if (live) vacuus.emit('inspect', {yaw: 0, pitch: 0, spin: 0, zoom: 1, panX: 0, panY: 0, light: p.light});
    }, [live, p.light]);
    function face(delta: number) {
        rotate((current) => (live || mesh ? current + delta : Math.max(-42, Math.min(42, current + delta))));
    }
    function portrait(index: number, angle: number) {
        const member = positions[index];
        if (member === undefined) return null;
        const facing = index === 0 ? angle : angle + (index === 1 ? 32 : -32);
        const id = 'member-' + index;
        const path = '../Basecamp/character/scout-' + p.skins[member];
        const suffix = facing > 21 ? '-right' : facing < -21 ? '-left' : '';
        return (
            <img
                key={index}
                id={id}
                class={'figure pose-' + index}
                src={mesh ? path + '.mesh.json#' + id : path + suffix + '.png'}
                data-yaw={mesh ? String(facing + [16, 5, 8][index]) : undefined}
                alt={scouts[member].name}
            />
        );
    }
    return (
        <div id="squad">
            <div class="backlight" />
            <svg class="glint" src="../Northbound/glint.svg" aria-hidden="true" />
            <svg id="summit" src="shelf.svg" aria-hidden="true" />
            <Spring to={turn} damping={0.95} frequency={3.5} precision={0.02}>
                {(angle) =>
                    live ? (
                        <LiveTeam angle={angle} names={positions.map((i) => scouts[i].name).join(', ')} />
                    ) : (
                        <div id="team">
                            {portrait(1, angle)}
                            {portrait(2, angle)}
                            {portrait(0, angle)}
                        </div>
                    )
                }
            </Spring>
            <div
                id="turn-team"
                vacuus-interactive=""
                onmousedown={(e) => {
                    if (e.button === 0) start.current = e.mouseX ?? null;
                }}
                onmousemove={(e) => {
                    if (start.current !== null && e.mouseX !== undefined) {
                        face((e.mouseX - start.current) * 0.43);
                        start.current = e.mouseX;
                    }
                }}
                onmouseup={() => {
                    start.current = null;
                }}
                onmouseout={() => {
                    start.current = null;
                }}
            />
            {controls &&
                [1, -1].map((n) => (
                    <button
                        key={n}
                        class="rotate"
                        id={n === 1 ? 'rotate-right' : 'rotate-left'}
                        aria-label={n === 1 ? 'Turn right' : 'Turn left'}
                        onClick={() => face(n * 42)}
                    >
                        <svg src="../Basecamp/chevron.svg" aria-hidden="true" />
                    </button>
                ))}
        </div>
    );
}

export function Menu({p, go, host}: View) {
    return (
        <div id="menu">
            <Squad p={p} live={host.scene} />
            <div id="mast">
                <Crest />
                <div class="eyebrow">THE NORTHERN RANGE / CHAPTER 01</div>
            </div>
            <div id="brand" class="display">
                NORTHBOUND
            </div>
            <div id="subtitle" class="display">
                EXPEDITION
            </div>
            <svg id="accent" src="../Northbound/swoosh.svg" aria-hidden="true" />
            <div id="motto">Three scouts. One cable. A storm on the horizon.</div>
            <FocusGroup id="start" ids={['prepare', 'records', 'settings']} initial="prepare" wrap>
                <button id="prepare" class="cta" onClick={() => go('crew')}>
                    Enter camp
                    <svg src="../Basecamp/chevron.svg" />
                </button>
                <button id="records" onClick={() => go('saves')}>
                    Expedition saves
                </button>
                <button id="settings" onClick={() => go('options')}>
                    Settings
                </button>
            </FocusGroup>
            <div id="mission">
                <div class="eyebrow">NEXT CROSSING</div>
                <div id="menu-destination" class="display">
                    {routes[p.route].label}
                </div>
                <div class="line-decor" />
                <div id="weather">
                    {forecast(p.route, p.light).summary} / {routes[p.route].alt} m
                </div>
            </div>
            <InputPrompt
                id="confirm"
                label="Select"
                bindings={{keyboard: 'Enter', gamepad: 'Gamepad_FaceButton_Bottom', touch: 'Touch1'}}
            />
            <div class="eyebrow" id="season">
                WINTER / 01
            </div>
        </div>
    );
}

function Guidance({
    view,
    entry,
    initial = entry,
    links,
    children,
}: {
    view: View;
    entry: string;
    initial?: string;
    links: FocusLinks;
    children: import('preact').ComponentChildren;
}) {
    const {p, go, page} = view;
    const edges: Record<string, FocusLinks[string]> = {...links};
    nav.forEach((key, i) => {
        edges[key] = {down: entry, left: i === 0 ? 'to-menu' : nav[i - 1], right: nav[i + 1]};
    });
    edges['to-menu'] = {right: nav[0], down: entry};
    const ids = Object.keys(edges);
    return (
        <FocusGroup id="navigation" ids={ids} links={edges} explicitOnly initial={initial}>
            <button id="to-menu" aria-label="Main menu" onClick={() => go('menu')}>
                <Crest />
            </button>
            <div id="tabs">
                {tabs.map(([name, title], i) => (
                    <button
                        id={nav[i]}
                        key={name}
                        class={name === page ? 'active' : ''}
                        aria-pressed={name === page}
                        onClick={() => go(name)}
                    >
                        {title}
                    </button>
                ))}
            </div>
            <div id="wallet" class="display">
                <svg src="../Basecamp/shard.svg" aria-hidden="true" />
                {p.inventory.shards}
            </div>
            {children}
        </FocusGroup>
    );
}

function Heading({overline, title}: {overline: string; title: string}) {
    return (
        <div class="heading">
            <div class="eyebrow">{overline}</div>
            <div class="display">{title}</div>
        </div>
    );
}

export function Lobby(props: View) {
    const {p, set, go, host} = props;
    const leader = scouts[p.leader];
    const toCrew = 'seat-' + leader.id;
    const members = scouts.slice(0, p.size).map((s, i) => ({...s, icon: clothes[p.skins[i]].icon}));
    const links: Record<string, FocusLinks[string]> = {
        count: {up: 'seat-' + members[p.size - 1].id, down: 'launch', right: 'fits'},
        launch: {up: 'count', right: 'fits', down: 'tab-crew'},
        fits: {up: 'rotate-left', down: 'launch'},
        'rotate-left': {left: toCrew, right: 'rotate-right', down: 'fits', up: 'daylight'},
        'rotate-right': {left: 'rotate-left', up: 'daylight', down: 'launch'},
        daylight: {up: 'tab-chart', left: 'fits', down: 'launch'},
    };
    clothes.forEach((c) => {
        links['fits-' + c.id] = links.fits;
    });
    members.forEach(({id}, i) => {
        links['seat-' + id] = {
            up: i === 0 ? 'tab-crew' : undefined,
            down: i === p.size - 1 ? 'count' : undefined,
            right: 'fits',
        };
    });
    return (
        <Guidance view={props} entry={toCrew} links={links}>
            <Heading overline="CHOOSE A LEADER" title="THE CREW" />
            <Squad p={p} live={host.scene} controls />
            <PartyRoster
                id="seat"
                members={members}
                leader={leader.id}
                onLead={(name) => set((old) => ({...old, leader: scouts.findIndex((s) => s.id === name)}))}
            />
            <button
                id="count"
                onClick={() =>
                    set((old) => {
                        const size = old.size === 3 ? 1 : old.size + 1;
                        return {...old, size, leader: Math.min(old.leader, size - 1)};
                    })
                }
            >
                Party size / {p.size} of 3
            </button>
            <div id="bonus">
                {leader.name} / {leader.bonus}
            </div>
            <div id="kit" class="eyebrow">
                OUTFIT / {clothes[p.skins[p.leader]].label.toUpperCase()}
            </div>
            <MomentumRail
                id="fits"
                width={422}
                spacing={138}
                height={105}
                label="Outfit"
                index={p.skins[p.leader]}
                items={clothes}
                onChange={(i) => set((old) => style(old, i))}
                render={(item) => <svg src={item.icon} aria-hidden="true" />}
            />
            <button id="daylight" onClick={() => set((old) => ({...old, light: (old.light + 1) % 3}))}>
                <svg src={forecast(p.route, p.light).icon} aria-hidden="true" />
                {lights[p.light]}
            </button>
            <button class="cta" id="launch" onClick={() => go('flight')}>
                Launch / {routes[p.route].label}
            </button>
        </Guidance>
    );
}

export function Shop(props: View) {
    const {p, set} = props;
    const [status, tell] = useState('A beacon widens all three timing zones for one trip.');
    return (
        <Guidance
            view={props}
            entry="shop-cell"
            links={{
                'shop-cell': {up: 'tab-shop', down: 'shop-crew'},
                'shop-rope': {up: 'tab-shop', down: 'shop-crew'},
                'shop-beacon': {up: 'tab-shop', down: 'shop-crew'},
                'shop-crew': {up: 'shop-cell', down: 'tab-shop'},
            }}
        >
            <Heading title="OUTFITTER" overline="SUPPLIES   /   WORKBENCH" />
            <div class="eyebrow" id="stock">
                ROPE {p.inventory.rope} CELLS {p.inventory.cell} BEACONS {p.inventory.beacon}
            </div>
            <TradePanel
                id="shop"
                balance={p.inventory}
                limits={capacities}
                offers={products}
                format={(cost) =>
                    Object.entries(cost)
                        .map(([name, n]) => n + ' ' + name)
                        .join(' + ')
                }
                onTrade={(offer, result) => {
                    if (!result.ok) {
                        tell(result.reason === 'missing' ? 'Need more ' + result.item : 'Pack is full');
                        return;
                    }
                    set((old) => {
                        if (old.inventory !== p.inventory) return old;
                        return {
                            ...old,
                            inventory: wallet(result.balance),
                            crafts: Math.min(99999, old.crafts + Number(offer.id === 'beacon')),
                        };
                    });
                    tell(offer.title + ' added to your pack');
                    cue('accept');
                }}
            />
            <div id="shop-status" class="notice" role="status">
                {status}
            </div>
            <button id="shop-crew" class="corner" onClick={() => props.go('crew')}>
                Back to camp
            </button>
        </Guidance>
    );
}

export function Journal(props: View) {
    const {p, set} = props;
    return (
        <Guidance
            view={props}
            entry="quest-forge"
            links={{
                'quest-forge': {up: 'tab-journal', right: 'journal-saves'},
                'quest-reach': {right: 'journal-saves'},
                'quest-signal': {down: 'journal-saves', right: 'journal-saves'},
                'journal-saves': {up: 'tab-journal', left: 'quest-signal', down: 'quest-forge'},
            }}
        >
            <Heading title="FIELD NOTES" overline="EXPEDITION QUESTS" />
            <QuestBoard
                id="quest"
                objectives={quests(p)}
                onClaim={(id) => {
                    set((old) => claim(old, id));
                    cue('reward');
                }}
            />
            <div id="record" class="side-card">
                <svg class="emblem" src="../Northbound/medal.svg" aria-hidden="true" />
                <div class="eyebrow">PERSONAL BEST</div>
                <div class="display" id="best">
                    {p.best} PTS
                </div>
                <div id="trips">Crossings / {p.trips}</div>
                <button id="journal-saves" class="cta" onClick={() => props.go('saves')}>
                    Save progress
                </button>
            </div>
        </Guidance>
    );
}

export function Archive(props: View) {
    const {p, set, host} = props;
    const [replace, arm] = useState(-1);
    const links: Record<string, FocusLinks[string]> = {};
    const slots = host.slots.map((slot, i) => {
        const id = 'logs-' + i;
        for (const suffix of ['-read', '-write']) links[id + suffix] = {up: 'tab-saves', down: 'tab-saves'};
        const saved = slot.progress;
        return {
            id: String(i),
            title: 'Slot 0' + (i + 1) + '   /   ' + (saved ? routes[saved.route].label : 'Empty'),
            busy: slot.busy,
            occupied: !!saved,
            summary:
                slot.error ??
                (saved
                    ? scouts[saved.leader].name +
                      '    /    ' +
                      saved.inventory.shards +
                      ' shards    /    ' +
                      saved.best +
                      ' pts'
                    : 'No expedition yet'),
        };
    });
    return (
        <Guidance view={props} entry="logs-0-write" links={links}>
            <Heading title="EXPEDITION SAVES" overline={host.native ? 'LOCAL PROFILE' : 'PREVIEW   /   IN MEMORY'} />
            <SaveSlots
                id="logs"
                slots={slots}
                onRead={(slot) => {
                    const loaded = host.slots[Number(slot)].progress;
                    if (loaded) {
                        set(() => loaded);
                        arm(-1);
                        host.report('Loaded slot ' + (Number(slot) + 1));
                    }
                }}
                onWrite={(slot) => {
                    const i = Number(slot);
                    if ((slots[i].occupied || host.slots[i].error) && replace !== i) {
                        arm(i);
                        host.report('Press Save again to replace slot ' + (i + 1));
                        return;
                    }
                    arm(-1);
                    host.write(i, p);
                }}
            />
            <div id="save-status" class="notice" role="status">
                {host.feedback || 'Choose a slot for your crew, inventory and route.'}
            </div>
        </Guidance>
    );
}

const fields = ['motion', 'contrast', 'volume', 'haptics', 'vsync', 'fps'] as const;

function Volume({host, label}: {host: Bridge; label: string}) {
    const level = host.draft.volume;
    function setVolume(value: number) {
        const volume = Math.max(0, Math.min(100, Math.round(value)));
        if (Number.isFinite(volume) && volume !== level) host.adjust({volume});
    }
    return (
        <div id="volume-row" class={host.pending ? 'locked' : ''}>
            <div id="volume-label" aria-hidden="true">{label}</div>
            <input
                type="range"
                id="volume"
                min="0"
                max="100"
                step="1"
                value={level}
                aria-label={label}
                aria-valuetext={level + '%'}
                disabled={host.pending || undefined}
                onchange={(e) => setVolume(Number(e.params.value))}
                onmousescroll={(e) => {
                    if (host.pending) return;
                    e.preventDefault();
                    setVolume(level - 5 * Math.sign(Number(e.params.wheel_delta_y)));
                }}
            />
            <div id="volume-value" aria-hidden="true">{level}%</div>
        </div>
    );
}

export function Settings(props: View) {
    const {draft, pending, remaining, message, adjust, apply, revert} = props.host;
    const labels = ['Motion', 'High contrast', 'Volume', 'Haptics', 'VSync', 'Frame limit'];
    const edges: Record<string, FocusLinks[string]> = {
        apply: {left: 'revert', up: 'fps', down: 'tab-options'},
        revert: {right: 'apply', up: 'fps', down: 'tab-options'},
    };
    fields.forEach((key, i) => {
        edges[key] = {
            up: fields[i - 1] ?? 'tab-options',
            down: fields[i + 1] ?? 'apply',
            right: key === 'volume' ? undefined : 'apply',
        };
    });
    function step(key: Exclude<keyof Options, 'volume'>) {
        if (key === 'fps')
            adjust({fps: ({0: 30, 30: 60, 60: 120, 120: 0} as Record<number, number>)[draft.fps] ?? 60});
        else adjust({[key]: !draft[key]});
    }
    return (
        <Guidance view={props} entry="motion" links={edges}>
            <Heading title="SETTINGS" overline="PLAYER   /   DISPLAY" />
            <div id="switches">
                {fields.map((key, i) =>
                    key === 'volume' ? (
                        <Volume key={key} label={labels[i]} host={props.host} />
                    ) : (
                        <button id={key} key={key} disabled={pending || undefined} onClick={() => step(key)}>
                            {labels[i]}
                            <div>{key === 'fps' ? draft.fps || 'Unlimited' : draft[key] ? 'On' : 'Off'}</div>
                        </button>
                    )
                )}
            </div>
            <div class="side-card" id="preferences">
                <svg class="emblem" src="../SummitOps/gear/goggles.svg" aria-hidden="true" />
                <div class="eyebrow">{pending ? 'AUTO REVERT   /   ' + remaining + ' s' : 'DISPLAY PREVIEW'}</div>
                <div id="settings-status" role="status">
                    {message || 'Apply, then confirm within 15 seconds to keep changes.'}
                </div>
                <button id="apply" class="cta" onClick={apply}>
                    {pending ? 'Confirm' : 'Apply'}
                </button>
                <button id="revert" onClick={revert}>
                    Revert
                </button>
            </div>
        </Guidance>
    );
}

const chart = {width: 960, height: 540, worldWidth: 1280, worldHeight: 720};

function useChartCamera(route: (typeof routes)[number]) {
    const {reducedMotion} = usePlayerPreferences();
    // At 1x every target projects to the same viewport. Retain the requested
    // position separately so the first zoom can move towards the selected pin.
    const target = useRef<MapCamera>({x: route.x, y: route.y, zoom: 1});
    const [camera, show] = useState(() => mapProjection(chart, target.current).camera);
    const frame = useRef(0);
    useLayoutEffect(() => {
        if (reducedMotion) show(mapProjection(chart, target.current).camera);
        return () => cancelAnimationFrame(frame.current);
    }, [reducedMotion]);

    function move(next: MapCamera, animate: boolean) {
        cancelAnimationFrame(frame.current);
        const start = mapProjection(chart, camera);
        const end = mapProjection(chart, next);
        const destination = {...next, zoom: end.camera.zoom};
        target.current = destination;
        if (
            !animate ||
            reducedMotion ||
            (start.left === end.left && start.top === end.top && start.scale === end.scale)
        ) {
            show(end.camera);
            return;
        }

        let first: number | undefined;
        function tick(now: number) {
            if (target.current !== destination) return;
            first ??= now;
            const t = Math.max(0, (now - first) / 400);
            if (t >= 1) return show(end.camera);
            // Interpolate the projected offsets and scale. The pin then travels
            // along a line between two visible positions even near map edges.
            const eased = t * t * (3 - 2 * t);
            const mix = (a: number, b: number) => a + (b - a) * eased;
            const scale = mix(start.scale, end.scale);
            show({
                x: (chart.width / 2 - mix(start.left, end.left)) / scale,
                y: (chart.height / 2 - mix(start.top, end.top)) / scale,
                zoom: mix(start.camera.zoom, end.camera.zoom),
            });
            frame.current = requestAnimationFrame(tick);
        }
        frame.current = requestAnimationFrame(tick);
    }

    function focus(point: (typeof routes)[number]) {
        move({x: point.x, y: point.y, zoom: target.current.zoom}, true);
    }
    function update(next: MapCamera) {
        if (next.zoom === camera.zoom) {
            // A drag cancels the flight. Its landing point becomes the new zoom anchor.
            if (next.x !== camera.x || next.y !== camera.y) move(next, false);
            return;
        }
        const zoom = (target.current.zoom * next.zoom) / camera.zoom;
        const point = zoom <= 1 ? route : target.current;
        move({x: point.x, y: point.y, zoom}, true);
    }
    return {camera, focus, update};
}

export function Chart(props: View) {
    const {p, set} = props;
    const route = routes[p.route];
    const {camera, focus, update} = useChartCamera(route);
    const initial = useRef('map-' + route.id);
    const projection = mapProjection(chart, camera);
    // Keep partly clipped labels out of the D-pad graph as the camera travels.
    const pins = routes.filter((point) => {
        const x = projection.left + projection.scale * point.x;
        const y = projection.top + projection.scale * point.y;
        return x >= 90 && x <= chart.width - 90 && y >= 26 && y <= chart.height - 26;
    });
    const entry = pins.includes(route) ? 'map-' + route.id : 'route-change';
    const zoomControl = camera.zoom >= 8 ? 'map-out' : 'map-in';
    const edges: Record<string, FocusLinks[string]> = {
        'map-out': {up: 'tab-chart', left: 'map-in', right: 'weather-change', down: 'chart-crew'},
        'map-in': {up: 'tab-chart', left: 'map-out', right: 'weather-change', down: 'chart-crew'},
        'weather-change': {up: 'route-change', down: 'chart-crew', left: zoomControl},
        'chart-crew': {up: 'weather-change', down: 'tab-chart', left: camera.zoom > 1 ? 'map-out' : 'map-in'},
        'route-change': {up: 'tab-chart', down: 'weather-change', left: zoomControl},
    };
    pins.forEach((r, i) => {
        edges['map-' + r.id] = {
            up: 'tab-chart',
            down: zoomControl,
            left: i ? 'map-' + pins[i - 1].id : 'route-change',
            right: i + 1 < pins.length ? 'map-' + pins[i + 1].id : 'route-change',
        };
    });
    function choose(i: number) {
        set((old) => ({...old, route: i}));
        focus(routes[i]);
    }
    return (
        <Guidance view={props} entry={entry} initial={initial.current} links={edges}>
            <Heading title="TRAIL MAP" overline="SELECT A DESTINATION" />
            <div id="map-holder" vacuus-interactive="">
                <TacticalMap
                    id="map"
                    label="Expedition route"
                    {...chart}
                    image="../SummitOps/topo.svg"
                    pins={pins}
                    selected={route.id}
                    camera={camera}
                    onChange={update}
                    onSelect={(id) => choose(routes.findIndex((r) => r.id === id))}
                />
            </div>
            <div id="forecast" class="side-card">
                <div class="eyebrow">
                    {route.level.toUpperCase()} / {route.distance} KM
                </div>
                <button id="route-change" class="display" onClick={() => choose((p.route + 1) % 3)}>
                    {route.label}
                </button>
                <RouteConditions id="conditions" forecast={forecast(p.route, p.light)} />
                <div id="recommendation">Wear {clothes[route.suit].label} for steadier aim.</div>
                <button id="weather-change" onClick={() => set((old) => ({...old, light: (old.light + 1) % 3}))}>
                    {lights[p.light]}
                </button>
                <button class="cta" id="chart-crew" onClick={() => props.go('crew')}>
                    To camp
                </button>
            </div>
        </Guidance>
    );
}
