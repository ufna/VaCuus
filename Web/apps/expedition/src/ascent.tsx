// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import {h, useLayoutEffect, useRef, useState} from '@vacuus/preact';
import {cue, FocusGroup, ParticleBurst, usePlayerPreferences} from '@vacuus/preact/game';
import {boost, finish, routes, takeOff, timing, travelMs, type Progress} from './model';

export type Reward = ReturnType<typeof finish>;

export function Ascent({p, complete, abandon}: {p: Progress; complete: (result: Reward) => void; abandon: () => void}) {
    const {reducedMotion} = usePlayerPreferences();
    const [flight, draw] = useState(takeOff);
    const current = useRef(flight);
    const [paused, setPause] = useState(false);
    const done = useRef(false);
    const route = routes[p.route];
    useLayoutEffect(() => {
        if (paused || done.current) return;
        let request: number,
            previous: number | undefined,
            active = true;
        function tick(now: number) {
            if (!active) return;
            const dt = Math.max(0, now - (previous ?? now));
            previous = now;
            const elapsed = Math.min(travelMs, current.current.elapsed + dt);
            current.current = {...current.current, elapsed};
            draw(current.current);
            if (elapsed >= travelMs) {
                done.current = true;
                complete(finish(p, current.current));
            } else request = requestAnimationFrame(tick);
        }
        request = requestAnimationFrame(tick);
        return () => {
            active = false;
            cancelAnimationFrame(request);
        };
    }, [paused]);
    function press() {
        if (done.current || paused) return;
        const next = boost(p, current.current);
        if (next === current.current) return;
        current.current = next;
        draw(next);
        if (next.marks[timing(p, next).gate] === 1) cue('boost');
    }
    const progress = flight.elapsed / travelMs;
    const {gate, needle, aim, width} = timing(p, flight);
    const remaining = Math.ceil((travelMs - flight.elapsed) / 100) / 10;
    const mark = flight.marks[gate];
    const distance = progress * 1190;
    const y = 468 - progress * 142 - progress * progress * 133;
    return (
        <div
            id="flight"
            onkeydown={(e) => {
                if (e.keyIdentifier === 81) {
                    e.preventDefault();
                    setPause(!paused);
                } else if (e.keyIdentifier === 1 && !paused) {
                    e.preventDefault();
                    press();
                }
            }}
            onvacuusback={(e) => {
                e.preventDefault();
                setPause(!paused);
            }}
        >
            <div class="eyebrow" id="crossing">
                CROSSING / {route.label.toUpperCase()}
            </div>
            <div class="display" id="altitude">
                {Math.round(1040 + (route.alt - 1040) * progress)} M
            </div>
            <div id="flight-time">{remaining.toFixed(1)} s</div>
            <div id="cableway">
                <svg id="cable" src="skyline.svg" aria-hidden="true" />
                <div
                    id="car"
                    style={{
                        left: 118 + distance + 'px',
                        top: y - 18 + 'px',
                        transform: 'rotate(' + (reducedMotion ? 0 : Math.sin(progress * 22) * 4) + 'deg)',
                    }}
                >
                    <svg src="../Northbound/car.svg" aria-hidden="true" />
                </div>
            </div>
            <div id="flight-status">
                <div id="booster" class="eyebrow">
                    GATE 0{gate + 1} OF 03
                </div>
                <div class="marks" aria-hidden="true">
                    {flight.marks.map((n, i) => (
                        <div key={i} class={'mark' + (n > 0 ? ' win' : n < 0 || i < gate ? ' miss' : '')} />
                    ))}
                </div>
                <div id="tip">
                    {mark > 0
                        ? 'Clean signal!'
                        : mark < 0
                          ? 'Signal missed'
                          : 'Boost when the marker enters the gold zone.'}
                </div>
                <div id="meter">
                    <div id="target" style={{left: (aim - width / 2) * 100 + '%', width: width * 100 + '%'}} />
                    <div id="needle" style={{left: needle * 100 + '%'}} />
                </div>
            </div>
            {paused ? (
                <FocusGroup id="paused" ids={['resume', 'abandon']} initial="resume" wrap>
                    <div class="display">PAUSED</div>
                    <button id="resume" class="cta" onClick={() => setPause(false)}>
                        Resume
                    </button>
                    <button id="abandon" onClick={abandon}>
                        Return to camp
                    </button>
                </FocusGroup>
            ) : (
                <FocusGroup id="run-controls" ids={['pause', 'boost']} initial="boost" wrap>
                    <button id="pause" onClick={() => setPause(true)}>
                        Pause
                    </button>
                    <button id="boost" class="cta" onClick={press}>
                        {mark ? 'Hold on' : 'Boost'}
                    </button>
                </FocusGroup>
            )}
        </div>
    );
}

export function Finish({
    p,
    result,
    again,
    back,
    journal,
}: {
    p: Progress;
    result: Reward;
    again: () => void;
    back: () => void;
    journal: () => void;
}) {
    return (
        <div id="finish">
            <div class="finish-aurora" />
            <div class="eyebrow">
                {routes[p.route].label.toUpperCase()} / {result.record ? 'NEW RECORD' : 'CROSSING COMPLETE'}
            </div>
            <div class="display">{['ARRIVAL', 'PATHFINDER', 'HIGH FLYER', 'FLAWLESS'][result.hits]}</div>
            <div id="stars">
                {[0, 1, 2].map((i) => (
                    <svg
                        key={i}
                        class={i < result.hits ? 'won' : 'dim'}
                        src="../Northbound/medal.svg"
                        aria-hidden="true"
                    />
                ))}
            </div>
            <div id="result-points" class="display">
                {result.score} PTS
            </div>
            <div id="loot">
                +{result.gain} shards{result.cells ? '   /   +1 cell' : ''} / {result.hits} of 3 signals
            </div>
            <FocusGroup id="result-actions" ids={['retry', 'camp', 'goals']} columns={3} initial="camp">
                <button id="retry" onClick={again}>
                    Retry
                </button>
                <button id="camp" class="cta" onClick={back}>
                    Back to camp
                </button>
                <button id="goals" onClick={journal}>
                    Quests
                </button>
            </FocusGroup>
            <ParticleBurst id="confetti" seed={result.score} count={76} power={810} duration={2050} gravity={730} />
        </div>
    );
}
