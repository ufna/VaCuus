// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import {h, render, useLayoutEffect, useRef, useState} from '@vacuus/preact';
import {cue, PlayerUI, SafeArea, SceneTransition, type ViewLayout} from '@vacuus/preact/game';
import {initial} from './model';
import {useBridge} from './bridge';
import {Archive, Chart, Journal, Lobby, Menu, Settings, Shop, type Page, type View} from './camp';
import {Ascent, Finish, type Reward} from './ascent';

function Expedition({layout}: {layout: ViewLayout}) {
    const host = useBridge();
    const [target, route] = useState<Page>('menu');
    const [visible, show] = useState<Page>('menu');
    const [p, set] = useState(initial);
    const [result, score] = useState<Reward | null>(null);
    const origin = useRef<Page>('crew');
    const scale = Math.min(layout.width / 1600, layout.height / 900);
    const x = (layout.width - 1600 * scale) / 2,
        y = (layout.height - 900 * scale) / 2;
    const play = host.draft.motion && (visible === 'menu' || visible === 'crew');
    useLayoutEffect(() => {
        if (host.native) vacuus.emit('sky', {playing: play});
    }, [host.native, play]);
    function go(next: Page) {
        if (visible === 'options' && next !== 'options' && !host.leave()) return;
        if (next === 'saves' || next === 'options') origin.current = visible === 'menu' ? 'menu' : 'crew';
        if (next === 'results') cue('reward');
        else if (target !== next) cue('select');
        route(next);
    }
    function back(e: VaCuusEvent) {
        if (visible === 'flight') return;
        if (visible === target && visible === 'menu') return;
        e.preventDefault();
        if (visible !== target) go(visible);
        else if (visible === 'saves' || visible === 'options') go(origin.current);
        else go(visible === 'crew' ? 'menu' : 'crew');
    }
    function draw(scene: string) {
        const page = scene as Page;
        const view: View = {page, p, set, go, host};
        switch (page) {
            case 'menu':
                return <Menu {...view} />;
            case 'crew':
                return <Lobby {...view} />;
            case 'shop':
                return <Shop {...view} />;
            case 'chart':
                return <Chart {...view} />;
            case 'journal':
                return <Journal {...view} />;
            case 'options':
                return <Settings {...view} />;
            case 'saves':
                return <Archive {...view} />;
            case 'flight':
                return (
                    <Ascent
                        p={p}
                        abandon={() => go('crew')}
                        complete={(r) => {
                            set(r.next);
                            score(r);
                            go('results');
                        }}
                    />
                );
            case 'results':
                return (
                    result && (
                        <Finish
                            p={p}
                            result={result}
                            back={() => go('crew')}
                            again={() => go('flight')}
                            journal={() => go('journal')}
                        />
                    )
                );
        }
    }
    return (
        <PlayerUI id="preferences-root" settings={{reducedMotion: !host.draft.motion, highContrast: host.draft.contrast}}>
            {host.media && play && <img id="sky" src="unreal://expedition-sky" vacuus-measure="92" alt="" />}
            <div class={'lighting light-' + p.light + ' page-' + visible} />
            <div class={'screen page-' + visible} />
            <div
                id="stage"
                class={host.draft.motion ? 'animated' : 'quiet'}
                style={{transform: 'translate(' + x + 'px, ' + y + 'px) scale(' + scale + ')'}}
                onkeydown={(e) => {
                    if (e.keyIdentifier === 81) back(e);
                }}
                onvacuusback={back}
            >
                {host.draft.motion && (
                    <div id="snow" aria-hidden="true">
                        <svg class="snow-back" src="../Basecamp/snow.svg" />
                        <svg class="snow-front" src="../Basecamp/snow.svg" />
                    </div>
                )}
                <SceneTransition
                    id="journey"
                    target={target}
                    onSwap={(next) => show(next as Page)}
                    duration={280}
                    curtain={(cover) => (
                        <div id="wipe" style={{opacity: String(cover)}}>
                            <div
                                class="streak"
                                style={{transform: 'translateX(' + Math.round((cover - 1) * 1100) + 'px)'}}
                            />
                            <svg class="cross" src="../Northbound/crest.svg" />
                        </div>
                    )}
                >
                    {draw}
                </SceneTransition>
            </div>
        </PlayerUI>
    );
}

const mount = document!.getElementById('mount')!;
render(
    <SafeArea id="workspace" tokens={{accent: '#66ffeb', focus: '#ffee55', panel: '#0f2a4a', radius: '12px'}}>
        {(layout) => <Expedition layout={layout} />}
    </SafeArea>,
    mount
);
vacuus.onUnload = () => render(null, mount);
