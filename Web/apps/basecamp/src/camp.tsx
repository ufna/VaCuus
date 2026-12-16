// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { h, render, useLayoutEffect, useRef, useState } from '@vacuus/preact';
import {
    cue, FocusGroup, InputPrompt, ParticleBurst, PlayerUI, SafeArea, ScreenRouter, StatComparison, useInputDevice,
    type FocusLinks, type Router, type ViewLayout, usePlayerPreferences,
} from '@vacuus/preact/game';
import { Airwaves, Cache, Radio, SupplyCrate, Trail, Wheel } from './briefing';
import { balance, camera, compare, confirmKey, outfits, previewPose, routes, snapshot } from './field';
import { useMotion } from './motion';

const host = vacuus as VaCuusHost & {basecampReady?:()=>void; meshTurntable?:boolean};

type ScreenContent = (router:Router)=>import('preact').ComponentChildren;

function Panel({router,render,onReturn}:{router:Router;render:ScreenContent;onReturn:()=>void}) {
    const {reducedMotion} = usePlayerPreferences();
    const [closing, close] = useState(false);
    const pending = useRef<null|(()=>boolean)>(null);
    function exit(commit:()=>boolean) {
        if (pending.current) return false;
        if (reducedMotion) return commit();
        if (commit===router.back) onReturn();
        pending.current = commit;
        close(true);
        return true;
    }
    useLayoutEffect(()=>{
        if (!closing) return;
        let start:number|undefined;
        let frame:number;
        function tick(now:number) {
            start ??= now;
            if (now-start>=135) pending.current?.();
            else frame = requestAnimationFrame(tick);
        }
        frame = requestAnimationFrame(tick);
        return ()=>cancelAnimationFrame(frame);
    },[closing]);
    return <div class={closing?'cover leaving':'cover'}>
        {render({...router,back:()=>exit(router.back),replace:name=>exit(()=>router.replace(name))})}
    </div>;
}

function HomeLayer({active,children}:{active:boolean;children:import('preact').ComponentChildren}) {
    const fade = useMotion({alpha:active?1:0});
    useLayoutEffect(()=>{
        if (fade.target.current.alpha!==Number(active)) fade.move({alpha:Number(active)},190);
    },[active]);
    const alpha = fade.value.alpha;
    return <div id="home-layer" style={{opacity:String(active?Math.max(.02,alpha):alpha),visibility:active||alpha?'visible':'hidden'}}>
        {children}
    </div>;
}

function Scout({suit, live, active}:{suit:number; live:boolean; active:boolean}) {
    const view = useMotion({angle:0, push:0});
    const {angle, push} = view.value;
    const zoom = 1+.6*push;
    const close = view.target.current.push>0;
    const sent = useRef(0);
    const drag = useRef<number|null>(null);
    const mesh = !live && host.meshTurntable;
    function rotate(delta:number, direct=false) {
        const base = direct ? view.position.current.angle : view.target.current.angle;
        const next = live || mesh ? base+delta : Math.max(-42,Math.min(42,base+delta));
        view.move({...view.target.current,angle:next},direct?0:450);
    }
    function front() {
        // Use the nearest forward turn even after dragging through multiple revolutions.
        view.move({...view.target.current,angle:Math.round(angle/360)*360},340);
    }
    useLayoutEffect(()=>{
        if (active && live) host.emit('outfit',{index:suit});
        drag.current = null;
    },[suit, live, active]);
    useLayoutEffect(()=>{
        if (live) {
            host.emit('inspect',camera(angle-sent.current,push));
            sent.current = angle;
        }
    },[angle,push,live]);
    const src = live ? 'unreal://vacuus-scout' : mesh ? 'character/scout-'+suit+'.mesh.json#scout' : snapshot(suit,angle);
    const prior = useRef({suit,src});
    const [ghost, setGhost] = useState('');
    const dissolve = useMotion({alpha:0});
    useLayoutEffect(()=>{
        if (mesh && prior.current.suit!==suit) {
            setGhost(prior.current.src);
            dissolve.move({alpha:1},0);
            dissolve.move({alpha:0},210);
        }
        prior.current = {suit,src};
    },[suit,src,mesh]);
    return <div id="look">
        <div id="glow"/>
        <svg id="platform" src="platform.svg" aria-hidden="true"/>
        <div id="viewfinder" class={close?'closeup':'full-body'}>
            <img id="scout" vacuus-measure="73" class={live?'live':previewPose(angle)} src={src}
                data-yaw={mesh ? String(12+angle) : undefined} data-zoom={mesh ? String(zoom) : undefined}
                style={{transform:live||mesh ? 'none' : 'scale('+zoom+')'}}
                alt={'Scout wearing the '+outfits[suit].name+' suit'}/>
            {mesh && ghost && dissolve.value.alpha>0 &&
                <img id="prior-suit" src={ghost} alt="" style={{opacity:String(dissolve.value.alpha)}}/>}
        </div>
        <div id="drag" vacuus-interactive="" onmousedown={e=>{if(e.button===0) drag.current=e.mouseX ?? null;}}
            onmousemove={e=>{
                if(drag.current===null || e.mouseX===undefined) return;
                rotate((e.mouseX-drag.current)*.48,true);
                drag.current=e.mouseX;
            }} onmouseup={()=>{drag.current=null;}} onmouseout={()=>{drag.current=null;}}/>
        <button id="left" class="turn" aria-label="Rotate left" onClick={()=>rotate(-42)}><svg src="chevron.svg"/></button>
        <button id="reset" class="turn" aria-label="Reset rotation" onClick={front}>Front</button>
        <button id="zoom-scout" class="turn" aria-pressed={close} onClick={()=>view.move({...view.target.current,push:close?0:1},360)}>{close?'Full suit':'Zoom'}</button>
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
    const [returning, showHome] = useState(false);
    function panel(focus:string, render:ScreenContent) {
        return {modal:true,focus,render:(router:Router)=><Panel router={router} render={render} onReturn={()=>showHome(true)}/>};
    }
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
                <svg id="logo" src="../Northbound/crest.svg" aria-hidden="true"/>
                <div id="wordmark">NORTHBOUND</div>
                <svg id="swoosh" src="../Northbound/swoosh.svg" aria-hidden="true"/>
                <svg id="weather-icon" src="weather.svg" aria-hidden="true"/>
                <div id="temp">−14°C</div>
                <svg id="currency" src="shard.svg" aria-hidden="true"/>
                <div id="shards" aria-live="polite">{balance(claim)}</div>
                <HomeLayer active={returning || router.current==='home'}>
                    <div id="head-line"/>
                    <div id="day" class="overline">EXPEDITION    /    DAY 07</div>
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
                        <InputPrompt id="select" label="Select" bindings={{keyboard:'Enter', gamepad:confirmKey, touch:'Touch1'}}/>
                        <InputPrompt id="navigate" label="Navigate" bindings={{keyboard:'Arrows',gamepad:'D-pad',touch:'Tap'}}/>
                    </div>
                    <button id="quick" onClick={()=>router.push('wheel','quick')}>
                        <svg src="wheel.svg" aria-hidden="true"/>
                        {device==='keyboard'? 'Q   /   Quick menu':'Quick menu'}
                    </button>
                    <div id="advice">{device==='gamepad'?'Choose a turn arrow to rotate':'Drag the scout to rotate'}</div>
                </HomeLayer>
            </FocusGroup>
        </div>;
    }
    return <PlayerUI id="settings" settings={{reducedMotion:quiet}}>
        <div id="canvas" class={quiet?'quiet-mode':''} style={{transform:'translate('+x+'px, '+y+'px) scale('+scale+')'}}>
            <ScreenRouter id="camp" initial="home" onChange={()=>showHome(false)} screens={{
                home:{focus:'sunburst',render:controls},
                trail:panel('route-'+routes[route].id,r=>
                    <Trail router={r} route={route} setRoute={track} scale={scale}/>),
                cache:panel('unseal',r=><Cache router={r} claimed={claim} award={award}/>),
                radio:panel('voice-advance',r=>
                    <Radio router={r} route={route} setRoute={track} heard={()=>answer(true)}/>),
                wheel:panel('wheel',r=><Wheel router={r} scale={scale} next={next}/>),
            }}/>
        </div>
    </PlayerUI>;
}

const mount = document!.getElementById('mount')!;
render(<SafeArea id="workspace" tokens={{accent:'#75ffec',focus:'#ffda2e',border:'#344863',panel:'#0f2a4a',radius:'8px'}}>
    {layout=><Expedition layout={layout}/>}
</SafeArea>,mount);
vacuus.onUnload = () => render(null,mount);
