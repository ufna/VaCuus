// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { h, render, useLayoutEffect, useRef, useState } from '@vacuus/preact';
import {
    cue, FocusGroup, InputPrompt, ParticleBurst, PlayerUI, SafeArea, ScreenRouter, StatComparison, useInputDevice,
    type FocusLinks, type Router, type ViewLayout,
} from '@vacuus/preact/game';
import { Airwaves, Cache, Radio, SupplyCrate, Trail, Wheel } from './briefing';
import { balance, camera, compare, outfits, previewPose, routes, snapshot } from './field';

const host = vacuus as VaCuusHost & {basecampReady?:()=>void};

function Scout({suit, live, active}:{suit:number; live:boolean; active:boolean}) {
    const [angle, pose] = useState(0);
    const [close, frame] = useState(false);
    const yaw = useRef(0);
    const drag = useRef<number|null>(null);
    function rotate(delta:number) {
        const next = live ? (yaw.current+delta)%360 : Math.max(-42,Math.min(42,yaw.current+delta));
        yaw.current = next;
        pose(next);
        if (live) host.emit('inspect',camera(delta,close));
    }
    useLayoutEffect(()=>{
        if (active && live) host.emit('outfit',{index:suit});
        drag.current = null;
    },[suit, live, active]);
    useLayoutEffect(()=>{
        if (live) host.emit('inspect',camera(0,close));
    },[close,live]);
    return <div id="look">
        <div id="glow"/>
        <svg id="platform" src="platform.svg" aria-hidden="true"/>
        <div id="viewfinder" class={close?'closeup':'full-body'}>
            <img id="scout" vacuus-measure="73" class={live?'live':previewPose(angle)} src={live ? 'unreal://vacuus-scout' : snapshot(suit,angle)}
                alt={'Scout wearing the '+outfits[suit].name+' suit'}/>
        </div>
        <div id="drag" vacuus-interactive="" onmousedown={e=>{if(e.button===0) drag.current=e.mouseX ?? null;}}
            onmousemove={e=>{
                if(drag.current===null || e.mouseX===undefined) return;
                rotate((e.mouseX-drag.current)*.48);
                drag.current=e.mouseX;
            }} onmouseup={()=>{drag.current=null;}} onmouseout={()=>{drag.current=null;}}/>
        <button id="left" class="turn" aria-label="Rotate left" onClick={()=>rotate(-42)}><svg src="chevron.svg"/></button>
        <button id="reset" class="turn" aria-label="Reset rotation" onClick={()=>rotate(-yaw.current)}>Front</button>
        <button id="zoom-scout" class="turn" aria-pressed={close} onClick={()=>frame(!close)}>{close?'Full suit':'Zoom'}</button>
        <button id="right" class="turn" aria-label="Rotate right" onClick={()=>rotate(42)}><svg src="chevron.svg"/></button>
    </div>;
}

function Snow() {
    return <div id="snow" aria-hidden="true">
        <svg class="snow-back" src="snow.svg"/>
        <svg class="snow-front" src="snow.svg"/>
    </div>;
}

function Dashboard({route, router, heard, claimed}:{route:number; router:Router; heard:boolean; claimed:boolean}) {
    const point = routes[route];
    return <div id="dashboard">
        <button class="card route-card" id="map" onClick={()=>router.push('trail','map')}>
            <svg id="topo" src="../SummitOps/topo.svg" aria-hidden="true"/>
            <div class="map-shade"/>
            <div class="overline">TRAIL MAP</div>
            <div id="beacon" style={{left:(point.x/1280*100)+'%',top:(point.y/720*100)+'%'}}/>
            <div class="card-title" id="destination">{point.label}</div>
            <div class="detail">{point.km} km   /   {point.altitude} m</div>
            <svg class="chevron" src="chevron.svg" aria-hidden="true"/>
        </button>
        <button class="card radio-card" id="radio" onClick={()=>router.push('radio','radio')}>
            <img class="avatar" src="../Northbound/pilot.png" alt=""/>
            <div class="overline">{heard?'RADIO':'INCOMING CALL'}</div>
            <div class="card-title">Juno</div>
            <Airwaves small/>
            <svg class="chevron" src="chevron.svg" aria-hidden="true"/>
        </button>
        <button class="card cache-card" id="cache" onClick={()=>router.push('cache','cache')}>
            <div class="overline">{claimed?'SHARDS RECEIVED':'SUPPLY DROP'}</div>
            <div class="card-title">{claimed?'Claimed':'Summit cache'}</div>
            <div class="detail">{claimed?'View reward':'Open cache'}</div>
            <SupplyCrate progress={claimed ? 1 : 0}/>
            {!claimed && <div class="spark" aria-hidden="true"/>}
        </button>
    </div>;
}

const links:FocusLinks = {
    sunburst:{right:'icebreaker',down:'equip',up:'motion'},
    icebreaker:{left:'sunburst',right:'afterglow',down:'equip',up:'motion'},
    afterglow:{left:'icebreaker',right:'map',down:'equip',up:'motion'},
    equip:{up:'icebreaker',right:'left',down:'quick'},
    left:{left:'equip',right:'reset',up:'afterglow',down:'quick'},
    reset:{left:'left',right:'zoom-scout',up:'afterglow',down:'quick'},
    'zoom-scout':{left:'reset',right:'right',up:'radio',down:'quick'},
    right:{left:'zoom-scout',right:'cache',up:'radio',down:'quick'},
    quick:{up:'reset',left:'equip',right:'cache'},
    map:{left:'afterglow',up:'motion',down:'radio'},
    radio:{left:'afterglow',up:'map',down:'cache'},
    cache:{left:'right',up:'radio',down:'quick'},
    motion:{left:'sunburst',down:'map',right:'icebreaker'},
};

function Expedition({layout}:{layout:ViewLayout}) {
    const [live, setLive] = useState(false);
    const [quiet, calm] = useState(false);
    const [suit, tryOn] = useState(0);
    const [equipped, wear] = useState(1);
    const [claim, setClaim] = useState(false);
    const claimed = useRef(false);
    const [route, track] = useState(2);
    const [heard, answer] = useState(false);
    const [flash, light] = useState(0);
    const device = useInputDevice();
    const scale = Math.min(layout.width / 1600,layout.height / 900);
    const x = (layout.width - 1600*scale)/2, y = (layout.height - 900*scale)/2;
    const suitInfo = outfits[suit];
    const current = suit===equipped;
    const next = ()=>tryOn(s=>(s+1)%outfits.length);
    useLayoutEffect(()=>{
        host.basecampReady = ()=>setLive(true);
        return ()=>{delete host.basecampReady;};
    },[]);
    function award() {
        if (claimed.current) return;
        claimed.current = true;
        setClaim(true);
        cue('reward');
    }
    function controls(router:Router) {
        function undo(e:VaCuusEvent) {
            if (!current && router.current==='home') {e.preventDefault();tryOn(equipped);}
        }
        return <div id="console" onvacuusback={undo} onkeydown={e=>{
            if (e.keyIdentifier===81) undo(e);
            if (e.keyIdentifier===28 && router.current==='home') {e.preventDefault();router.push('wheel');}
        }}>
            {!quiet && <Snow/>}
            <FocusGroup id="home-nav" ids={Object.keys(links)} links={links} explicitOnly>
                <div id="head-line"/>
                <svg id="logo" src="../Northbound/crest.svg" aria-hidden="true"/>
                <div id="wordmark">NORTHBOUND</div>
                <svg id="swoosh" src="../Northbound/swoosh.svg" aria-hidden="true"/>
                <div id="day" class="overline">EXPEDITION    /    DAY 07</div>
                <svg id="weather-icon" src="weather.svg" aria-hidden="true"/>
                <div id="temp">−14°C</div>
                <svg id="currency" src="shard.svg" aria-hidden="true"/>
                <div id="shards" aria-live="polite">{balance(claim)}</div>
                <Scout suit={suit} live={live} active={router.current==='home'}/>
                <button id="motion" class="turn" aria-label="Reduce interface motion" aria-pressed={quiet}
                    onClick={()=>calm(!quiet)}>{quiet?'FX off':'FX on'}</button>
                <div id="locker" class={current?'is-equipped':'trying'}>
                    <div class="headline">BASECAMP</div>
                    <div class="overline" id="loadout">SELECT YOUR SUIT</div>
                    <div id="wardrobe">
                        {outfits.map((item,i)=><button id={item.id} key={item.id} class={'suit '+item.id+(i===suit?' fitting':'')}
                            aria-label={item.name+(i===equipped?', equipped':'')} aria-pressed={i===suit} onClick={()=>tryOn(i)}>
                            <svg class="jacket" src={item.id+'.svg'} aria-hidden="true"/>
                            {i===equipped && <svg class="tick" src="check.svg" aria-hidden="true"/>}
                        </button>)}
                    </div>
                    <div id="suit-name">{suitInfo.name}</div>
                    <div class="overline" id="suit-type">{suitInfo.type.toUpperCase()}</div>
                    <div id="equipped">{current?'Equipped':'Compared to '+outfits[equipped].name}</div>
                    <StatComparison id="stats" rows={compare(suit,equipped)} label="Suit performance"/>
                    <button class="gold" id="equip" onClick={()=>{
                        if(current) next(); else {wear(suit);light(n=>n+1);}
                    }}>{current?'Try next suit':'Equip '+suitInfo.name}</button>
                    {flash>0 && <div id="flare"><ParticleBurst id="fitted" seed={flash} count={27} power={320}/></div>}
                </div>
                <Dashboard route={route} heard={heard} claimed={claim} router={router}/>
                <div id="foot-line"/>
                <div id="hint">
                    <InputPrompt id="select" label="Select" bindings={{keyboard:'Enter', gamepad:'Gamepad_FaceButton_Bottom', touch:'Touch1'}}/>
                    <InputPrompt id="navigate" label="Navigate" bindings={{keyboard:'Arrows',gamepad:'D-pad',touch:'Tap'}}/>
                </div>
                <button id="quick" onClick={()=>router.push('wheel','quick')}>
                    <svg src="wheel.svg" aria-hidden="true"/>
                    {device==='keyboard'? 'Q   /   Quick menu':'Quick menu'}
                </button>
                <div id="advice">{device==='gamepad'?'Choose a turn arrow to rotate':'Drag the scout to rotate'}</div>
            </FocusGroup>
        </div>;
    }
    return <PlayerUI id="settings" settings={{reducedMotion:quiet}}>
        <div id="canvas" class={quiet?'quiet-mode':''} style={{transform:'translate('+x+'px, '+y+'px) scale('+scale+')'}}>
            <ScreenRouter id="camp" initial="home" screens={{
                home:{focus:'sunburst',render:controls},
                trail:{modal:true,focus:'route-'+routes[route].id,render:r=>
                    <Trail router={r} route={route} setRoute={track} scale={scale}/>},
                cache:{modal:true,focus:'unseal',render:r=><Cache router={r} claimed={claim} award={award}/>},
                radio:{modal:true,focus:'voice-advance',render:r=>
                    <Radio router={r} route={route} setRoute={track} heard={()=>answer(true)}/>},
                wheel:{modal:true,focus:'wheel',render:r=><Wheel router={r} scale={scale} next={next}/>},
            }}/>
        </div>
    </PlayerUI>;
}

const mount = document!.getElementById('mount')!;
render(<SafeArea id="workspace" tokens={{accent:'#75ffec',focus:'#ffda2e',border:'#344863',panel:'#0f2a4a',radius:'8px'}}>
    {layout=><Expedition layout={layout}/>}
</SafeArea>,mount);
vacuus.onUnload = () => render(null,mount);
