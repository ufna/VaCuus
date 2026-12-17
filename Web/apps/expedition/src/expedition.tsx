// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import {h, render, useLayoutEffect, useRef, useState} from '@vacuus/preact';
import {cue, PlayerUI, SafeArea, type ViewLayout} from '@vacuus/preact/game';
import {initial} from './model';
import {useBridge} from './bridge';
import {Archive, Chart, Journal, Lobby, Menu, Settings, Shop, type Page, type View} from './camp';
import {Ascent, Finish, type Reward} from './ascent';

function Expedition({layout}: {layout: ViewLayout}) {
    const host = useBridge();
    const [page, route] = useState<Page>('menu');
    const [p, set] = useState(initial);
    const [result, score] = useState<Reward | null>(null);
    const origin = useRef<Page>('crew');
    const portrait = layout.height > layout.width;
    const stacked = portrait || layout.width < 630;
    const creditSize = Math.max(12, Math.min(24, Math.round(layout.width / (portrait ? 29 : 86))));
    const creditHeight = creditSize * (stacked ? 4 : 2.4);
    // Keep the footer legible on a phone. The lowest landscape card ends at y=867.
    const width = portrait ? 1000 : 1600;
    const height = portrait ? 1600 : 900;
    const available = Math.max(1, layout.height - creditHeight);
    const scale = Math.min(layout.width / width, layout.height / height, available / (portrait ? height : 874));
    const x = (layout.width - width * scale) / 2;
    const y = portrait
        ? (available - height * scale) / 2
        : Math.min((layout.height - height * scale) / 2, available - 874 * scale);
    const cropWidth = Math.round(941 * layout.aspect);
    const play = host.draft.motion && (page === 'menu' || page === 'crew');
    useLayoutEffect(() => {
        if (host.native) vacuus.emit('sky', {playing: play});
    }, [host.native, play]);
    function go(next: Page) {
        if (page === 'options' && next !== 'options' && !host.leave()) return;
        if (next === 'saves' || next === 'options') origin.current = page === 'menu' ? 'menu' : 'crew';
        if (next === 'results') cue('reward');
        else if (page !== next) cue('select');
        route(next);
    }
    function back(e: VaCuusEvent) {
        if (page === 'flight') return;
        if (page === 'menu') return;
        e.preventDefault();
        if (page === 'saves' || page === 'options') go(origin.current);
        else go(page === 'crew' ? 'menu' : 'crew');
    }
    function draw() {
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
            <img
                id="background"
                src="../Northbound/summit.png"
                alt=""
                rect={portrait ? Math.round((1672 - cropWidth) / 2) + ' 0 ' + cropWidth + ' 941' : undefined}
            />
            {host.media && play && <img id="sky" src="unreal://expedition-sky" vacuus-measure="92" alt="" />}
            <div class={'lighting light-' + p.light + ' page-' + page} />
            <div class={'screen page-' + page} />
            <div
                id="stage"
                class={(host.draft.motion ? 'animated' : 'quiet') + (portrait ? ' portrait' : '')}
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
                <div id="journey" key={page}>
                    {draw()}
                </div>
            </div>
            <div
                id="demo-credit"
                class={stacked ? 'stacked' : ''}
                style={{fontSize: creditSize + 'px', height: creditHeight + 'px'}}
            >
                <div class="demo-label">
                    <div class="demo-name">VaCuus UI plugin demo</div>
                    <div>Not a full game</div>
                </div>
                {host.native && (
                    <div class="engine-credit">
                        <svg src="unreal.svg" aria-hidden="true" />
                        <div>Made with Unreal Engine 5{host.web ? ' for Web' : ''}</div>
                    </div>
                )}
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
