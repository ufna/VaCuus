// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, render } from '@vacuus/preact';
import { clamp, Expedition, gear } from './expedition';

const game = new Expedition();
game.auto = !!document.getElementById('showcase');
const count = (n: number) => Array.from({length: n}, (_, i) => i);

function choose(index: number) {
    if (game.phase !== 'kit') return;
    game.auto = false;
    game.select(index);
    paint();
    node('gear-' + game.item.id).focus();
}

function act() {
    game.auto = false;
    game.act();
    paint();
}

function reset(auto = false) {
    game.reset(auto);
    paint();
}

function Action({id, label}: {id: string, label: string}) {
    return <button id={id} class="action" onClick={act} aria-label={label}>
        <svg src="boost.svg"/><div class="action-label">{label}</div>
    </button>;
}

function Inventory() {
    return <div id="belt">
        {gear.map((item, i) =>
            <button key={item.id} id={'gear-' + item.id} class="tile" aria-label={item.name}
                    onClick={() => choose(i)} style={{left: (i * 167 + 6) + 'px'}}>
                <svg class="socket" src="slot.svg"/>
                <svg class="selected" src="select.svg"/>
                <img id={'item-' + i} rect={(i%3)*512 + ' ' + (i<3?0:512) + ' 512 512'} src="gear.png" alt={item.name}/>
            </button>)}
    </div>;
}

function Route() {
    return <div id="panel">
        <svg id="chart" src="panel.svg"/>
        <div id="pack">{count(8).map(i => <div key={i} id={'bar-' + i} class="bar" style={{left: (i * 16) + 'px'}}/>)}</div>
        <div id="weight">8 / 16 KG</div>
        <div id="trail">
            <svg src="trail.svg"/><svg id="upper" src="shortcut.svg"/><svg id="lower" src="detour.svg"/>
            <div id="ping"><div id="pulse"/></div>
        </div>
        <div class="legend" id="detour"><div class="line"><div/><div/></div>DETOUR</div>
        <div class="legend" id="shortcut"><div class="line"><div/><div/></div>SHORTCUT</div>
        <div id="detail">
            <div id="name">STORM COMPASS</div>
            <div id="slashes"><div/><div/><div/></div>
            <svg id="meters" src="meters.svg"/>
            <div class="stat" id="range">+2 RANGE</div><div class="stat" id="speed">-1 SPEED</div>
        </div>
        <Action id="equip" label="EQUIP"/>
    </div>;
}

const baseAltitude = 2350;
const altitudeDigits = count(String(baseAltitude).length).map(i => 'elevation-' + i);

function Ride() {
    return <div id="ride">
        <div id="altimeter">
            <div id="elevation" aria-label={baseAltitude + ' metres'}>
                {altitudeDigits.map((id, i) => <span key={id} id={id} aria-hidden="true">{String(baseAltitude)[i]}</span>)}
                <span id="elevation-unit" aria-hidden="true">M</span>
            </div>
            <div id="route-name">SHORTCUT</div>
        </div>
        <div id="lock">ROUTE LOCKED</div>
        <div id="dashboard">
            <svg id="console" src="dash.svg"/>
            <div id="gate">GATE 01 / 03</div><div id="hint">BOOST IN THE YELLOW ZONE</div>
            <div id="track"><div id="zone"/><div id="needle"/></div>
            <Action id="boost" label="BOOST"/>
        </div>
        <div id="feedback">PERFECT</div>
        <div id="result">
            <svg id="banner" src="result.svg"/>
            {count(3).map(i => <svg class="medal" key={i} id={'medal-'+i} src="medal.svg"
                style={{left:(477+i*78)+'px'}}/>)}
            <div id="eyebrow">SUMMIT   /   3 840 M</div>
            <div id="finish">RIDGE CLEAR</div>
            <div id="score">3 / 3 BOOSTS</div>
            <Action id="return" label="GEAR"/>
        </div>
    </div>;
}

function Northbound() {
    return <div id="stage">
        <div id="world">
            <img id="peaks" src="summit.png" alt="Observatory on the ice ridge"/>
            <svg id="cable" src="line.svg"/><svg id="cab" src="car.svg"/>
        </div>
        <div id="pilot">
            <img src="pilot.png" alt="Expedition leader"/><svg id="flare" src="glint.svg"/>
        </div>
        <div id="snow" aria-hidden="true">{count(52).map(i =>
            <div class={i%4 === 0 ? 'flake streak' : 'flake'} id={'snow-' + i} key={i}/>)}</div>
        <div id="shade"/>
        <div id="brand"><svg id="crest" src="crest.svg"/><div>NORTHBOUND</div><svg id="swoosh" src="swoosh.svg"/></div>
        <Route/><Inventory/><Ride/>
        <div id="sparks" aria-hidden="true">{count(24).map(i =>
            <div class={'spark ink-'+i%3} id={'spark-'+i} key={i}/>)}</div>
        <div id="keys">A / D    SELECT</div>
        <button id="mode" onClick={() => reset(game.phase === 'kit' && !game.auto)}>PLAY DEMO</button>
        <div id="wipe" aria-hidden="true"><div/><div/><svg src="crest.svg"/></div>
    </div>;
}

render(<Northbound/>, document.getElementById('mount')!);

// Keep scene nodes alive across state changes. Only motion properties change on most frames.
const nodes = new Map<string, HTMLElement>();
const last = new Map<string, string>();
function node(id: string) {
    if (!nodes.has(id)) nodes.set(id, document.getElementById(id)!);
    return nodes.get(id)!;
}
function style(id: string, prop: string, value: string) {
    const key = id + '.' + prop;
    if (last.get(key) === value) return;
    node(id).style.setProperty(prop, value);
    last.set(key, value);
}
function label(id: string, text: string) {
    if (last.get(id) === text) return;
    (node(id).firstChild as Text).data = text;
    last.set(id, text);
}
const px = (n: number) => n.toFixed(2) + 'px';
const fade = (id: string, x: number) => style(id, 'opacity', clamp(x).toFixed(3));
const show = (id: string, on: boolean) => style(id, 'display', on ? 'block' : 'none');
const ease = (x: number) => 1 - Math.pow(1 - clamp(x), 3);
const smooth = (x: number) => clamp(x)**2 * (3 - 2*clamp(x));
const move = (id: string, x: number, y: number, scale = 1, angle = 0) =>
    style(id, 'transform', 'translate(' + px(x) + ', ' + px(y) + ') scale(' +
        scale.toFixed(4) + ') rotate(' + angle.toFixed(2) + 'deg)');

function routeDot(t: number) {
    const path = game.shortcut ? [[35,139],[145,98],[248,78],[350,81],[419,114]]
        : [[35,139],[56,147],[73,164],[100,168],[133,165],[159,174],[201,199],
            [233,201],[274,190],[316,160],[361,163],[392,153],[402,131],[419,114]];
    const s = ((t/2.2)%1) * (path.length - 1);
    const i = Math.floor(s);
    const [x,y] = path[i];
    move('ping', x + (path[i+1][0]-x)*(s-i), y + (path[i+1][1]-y)*(s-i));
    const wave = (t*1.6)%1;
    move('pulse',0,0,1+wave*1.7);
    fade('pulse',1-wave);
}

function equipment(t: number, open: number) {
    const {item, selected, previous, shortcut} = game;
    const age = t - game.changed;
    const bounce = Math.sin(Math.PI * clamp(age/.34));
    const travel = ease(age/.25);
    label('name', item.name);
    label('weight', item.kg + ' / 16 KG');
    for (let i=0; i<8; i++) style('bar-'+i, 'background-color',
        2*i+1 < item.kg ? '#ffdf12' : 2*i+1 === item.kg ? '#ff7d13' : '#49628b');
    for (const stat of ['range', 'speed'] as const) {
        const value = item[stat];
        label(stat, (value > 0 ? '+' : '') + value + ' ' + stat.toUpperCase());
        style(stat, 'color', value > 0 ? '#6dff44' : value < 0 ? '#ff512b' : '#fbfaff');
    }
    move('detail', (1-ease(age/.4))*135, 0);
    fade('detail', .25 + age*4);
    move('equip', -bounce * 9, 0, 1 + .012*Math.sin(4*t));
    fade('upper', shortcut ? 1 : .22);
    show('lower', !shortcut);
    style('shortcut', 'color', shortcut ? '#ffe100' : '#d5e0f6');
    style('detour', 'color', shortcut ? '#d5e0f6' : '#ffe100');
    routeDot(age);

    gear.forEach(({id}, i) => {
        const active = selected === i;
        const key = 'gear-' + id;
        const lift = game.phase === 'kit' ? ease((game.age - .12 - i*.054)/.43) : open;
        const offset = (index: number) => i === index ? (i === 0 ? 14 : 0) : (i < index ? -10 : 25);
        const x = offset(previous)*(1-travel) + offset(selected)*travel;
        const emphasis = (previous === i ? 1-travel : 0) + (active ? travel : 0);
        move(key, x, (1-lift)*310 - emphasis*(14 + 8*bounce), .93 + .19*emphasis);
        move('item-'+i, 0, emphasis*(-4+Math.sin(3*t)*4), 1+emphasis*(.07 + bounce*.1), -emphasis*bounce*9);
        const pressed = String(active);
        if (last.get(key) !== pressed) {
            node(key).setAttribute('aria-pressed', pressed);
            if (active) node(key).classList.add('picked');
            else node(key).classList.remove('picked');
            last.set(key, pressed);
        }
    });
}

function ride() {
    const {now, phase, age, progress, hit, marker, radius, target, gate} = game;
    const finish = phase === 'finish';
    show('lock', !finish && age < 1.17);
    fade('lock', Math.min((age - .22)*5,(1.17-age)*5));
    move('lock', 0, 0, 1 + .85*(1-ease((age-.19)/.33)), -5);
    const metres = String(Math.round(baseAltitude + progress*1490));
    if (last.get('elevation') !== metres) {
        altitudeDigits.forEach((id, i) => label(id, metres[i]));
        node('elevation').setAttribute('aria-label', metres + ' metres');
        last.set('elevation', metres);
    }
    label('route-name', game.shortcut ? 'SHORTCUT' : 'DETOUR');
    move('altimeter', 470 * (1-ease((age-.35)/.48)), 0);
    show('dashboard', !finish);
    show('result', finish);
    const flash = now - game.pressed;
    fade('feedback', 1 - (flash-.23)*2.8);
    label('feedback', hit ? 'PERFECT  -0.30' : 'MISSED');
    style('feedback','color',hit ? '#ceff41' : '#ff6845');
    move('feedback', 0, -85*clamp(flash), 1+.47*(1-ease(flash/.2)), -4);
    if (finish) {
        move('result', -980*(1-ease(age/.45)),0);
        for (let i=0; i<3; i++) {
            const pop = clamp((age-.32-i*.21)/.25);
            move('medal-'+i,0,-52*(1-ease(pop)),.1+.9*pop+.4*Math.sin(Math.PI*pop),-50*(1-pop));
            fade('medal-'+i,pop*(i < game.hits ? 1 : .15));
        }
        label('score', game.hits + ' / 3 BOOSTS    /    ' + game.seconds.toFixed(2) + ' SEC');
        return;
    }
    move('dashboard',0,330*(1-ease((age-.5)/.4)));
    label('gate', 'GATE  0' + (gate+1) + ' / 03');
    label('hint', game.lastGate === gate ? (hit ? 'BOOST LOCKED' : 'GATE MISSED') : 'BOOST IN THE YELLOW ZONE');
    style('zone','left',px((target-radius)*660));
    style('zone','width',px(2*radius*660));
    move('needle', marker*660, 0);
    move('boost',0,0,game.inZone && game.lastGate !== gate ? 1.07 : 1);
    fade('boost',game.lastGate === gate ? .57 : 1);
}

function paint() {
    const {now: t, phase, age, auto} = game;
    const {width, height} = vacuus.view;
    const scale = Math.min(width/1600, height/900);
    move('stage', (width-1600*scale)/2, (height-900*scale)/2, scale);
    const kit = phase === 'kit';
    const open = kit ? ease(age/.66) : phase === 'ride' ? 1-smooth(age/.56) : 0;
    const leave = kit ? 0 : phase === 'ride' ? smooth((age-.15)/.74) : 1;
    const progress = kit ? 0 : game.progress;
    const gust = game.hit ? 1-clamp((t-game.pressed)/.48) : 0;
    const depth = leave*(.32-.22*progress);
    const jitter = gust * Math.sin(t*82)*5;
    move('world',depth*(620-1280*progress)+Math.sin(t*.27)*11, jitter+Math.cos(t*.45)*6 - 135*leave*(1-progress), 1.04+depth+gust*.04);
    const cableX = (695 + 108*Math.sin(t*.32))*(1-leave) + (208+721*progress)*leave;
    move('cab',cableX-50, 580-cableX*.21, 1.03-cableX*.00042 + leave*.21*(1-progress), Math.sin(t*2.7)*3+gust*9);
    move('pilot', -930*(1-open) + 5*Math.sin(t*.71), 68*(1-open) + 4*Math.sin(t*1.7), 1+.004*Math.cos(t*1.7));
    const flare = Math.pow(Math.max(0, Math.sin(t*2.6)),9);
    fade('flare',flare*.93);
    move('flare',0,0,.4+flare,20*Math.cos(t*2.6));
    move('brand', -590*(1-ease(t/.48)),0,1,-2);
    // Prime strides distribute flakes reproducibly, even on a headless fixed-step capture.
    for (let i=0; i<52; i++) {
        const period = i%4 === 0 ? 2.8 : 6 + (i%7);
        const p = ((t + (i*37)%29)/period + .381*i)%1;
        const x = ((i*613 + (1-p)*1180)%1710) - 48;
        move('snow-'+i,x,p*1000 - 50, .65+.21*(i%6),-34);
    }
    show('panel', open > 0 || kit);
    show('belt', open > 0 || kit);
    show('ride', !kit);
    if (open > 0 || kit) {
        move('panel', 850*(1-open),0);
        equipment(t,open);
    }
    if (!kit) ride();
    const won = phase === 'finish';
    const burst = won ? age - .27 : game.hit ? t-game.pressed : 10;
    show('sparks', burst >= 0 && burst < 1.15);
    if (burst >= 0 && burst < 1.15) {
        const radius = ease(burst/1.26);
        fade('sparks', (1.15-burst)*1.7);
        for (let i=0; i<24; i++) {
            const angle = 2.4*i;
            const distance = radius * (148+(i*193)%580);
            const x = (won ? 625 : 800) + Math.cos(angle)*distance;
            const y = (won ? 239 : 480) + Math.sin(angle)*distance*.64 + burst**2*330;
            move('spark-'+i,x,y,.55+(i%5)*.24,angle*57 + burst*290);
        }
    }
    // Cover the camera cut as the automatic trip wraps back to the kit.
    const transition = game.transition;
    show('wipe',transition !== null);
    if (transition !== null) move('wipe', -2450*transition,0);
    show('keys',kit && !auto);
    fade('keys',open);
    label('mode', auto ? 'STOP DEMO' : kit ? 'PLAY DEMO' : 'BACK TO GEAR');
}

const held = new Set<number>();
document.addEventListener('keydown', event => {
    // Rml::Input::KeyIdentifier (Input.h), including the top row's 1..6.
    const key = event.keyIdentifier;
    if (key === 1 || key === 72) {
        event.preventDefault();
        if (held.has(key)) return;
        held.add(key);
        const target = event.target?.id || '';
        if (target === 'mode') reset(game.phase === 'kit' && !game.auto);
        else if (game.phase === 'kit' && target.startsWith('gear-') &&
                 target !== 'gear-' + game.item.id)
            choose(gear.findIndex(item => 'gear-' + item.id === target));
        else act();
    } else if (key === 81 || key === 69) reset();
    else if (game.phase === 'kit') {
        if (key === 90 || key === 92) event.preventDefault();
        if (key === 90 || key === 12) choose(game.selected - 1);
        if (key === 92 || key === 15) choose(game.selected + 1);
        if (key >= 3 && key <= 8) choose(key - 3);
    }
});
document.addEventListener('keyup', e => held.delete(e.keyIdentifier));
let previous: number | undefined;
function tick(ms: number) {
    game.advance(previous === undefined ? 0 : Math.max(0, Math.min(.1,(ms-previous)/1000)));
    previous = ms;
    paint();
    if (last.get('phase') !== game.phase && game.age > .1) {
        node(game.phase === 'kit' ? 'equip' : game.phase === 'ride' ? 'boost' : 'return').focus();
        last.set('phase',game.phase);
    }
    requestAnimationFrame(tick);
}
paint();
requestAnimationFrame(tick);
