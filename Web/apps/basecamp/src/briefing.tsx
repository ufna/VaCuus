// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { h, useState } from '@vacuus/preact';
import {
    BranchingDialogue, FocusGroup, ParticleBurst, RadialMenu, TacticalMap, Timeline, usePlayerPreferences, mapProjection,
    type MapCamera, type Router,
} from '@vacuus/preact/game';
import { useMotion } from './motion';
import { actions, chart, confirmKey, forecast, outfits, overview, reward, routes } from './field';

type Modal = {router:Router};
type PathPicker = Modal & {route:number; setRoute:(index:number)=>void};

export function Trail({router, route, setRoute, scale}: PathPicker & {scale:number}) {
    const [target, choose] = useState(route);
    const view = useMotion<MapCamera>(overview);
    const marker = useMotion({x:routes[route].x,y:routes[route].y});
    const camera = view.value;
    const point = routes[target];
    const geometry = {...chart,width:864,height:486};
    const {left,top,scale:unit} = mapProjection(geometry,camera);
    const x = left+marker.value.x*unit, y = top+marker.value.y*unit;
    function pick(i:number) {
        choose(i);
        const {x,y} = routes[i];
        marker.move({x,y},400);
        const {zoom} = view.target.current;
        if (zoom>1) view.move(mapProjection(geometry,{x,y,zoom}).camera,490);
    }
    function update(next:MapCamera) {
        if (next.zoom===camera.zoom) return view.move(next,0);
        const zoom = next.zoom===1 || next.zoom===8 ? next.zoom : view.target.current.zoom * next.zoom / camera.zoom;
        const center = view.target.current.zoom===1 ? point : view.target.current;
        view.move(mapProjection(geometry,{x:center.x,y:center.y,zoom}).camera,520);
    }
    const ids = ['pass','lake','peak'].map(key=>'route-'+key);
    return <div id="trail-board" class="modal-panel enter">
        <FocusGroup id="trail-focus" ids={[...ids,'plot','return','trail-in','trail-out','trail-pass','trail-lake','trail-peak']}
            explicitOnly links={{
                'route-pass':{down:'route-lake',right:'trail-in',up:'return'},
                'route-lake':{up:'route-pass',down:'route-peak',right:'trail-in'},
                'route-peak':{up:'route-lake',down:'plot',right:'trail-in'},
                plot:{up:'route-peak',right:'return',down:'return'},
                return:{up:'plot',left:'plot',down:'route-pass'},
                'trail-in':{up:'trail-peak',down:'plot',left:'trail-out',right:'route-pass'},
                'trail-out':{up:'trail-lake',down:'plot',left:'route-pass',right:'trail-in'},
                'trail-pass':{right:'trail-lake',down:'plot',left:'route-pass'},
                'trail-lake':{left:'trail-pass',right:'trail-peak',down:'plot',up:'route-lake'},
                'trail-peak':{down:'plot',left:'trail-lake',right:'route-peak'},
            }}>
            <div class="overline">ROUTE PLANNER   /   07</div>
            <div class="headline">TRAIL MAP</div>
            <div id="route-list">{routes.map((site,i) => <button key={site.id} id={ids[i]}
                class={'route' + (i===target?' active':'')} aria-pressed={i===target}
                onClick={()=>pick(i)}>{site.label}<span class="distance">{site.km} km</span></button>)}</div>
            <div key={point.id} id="brief">{point.brief}</div>
            <div key={'suit-'+point.id} class="overline" id="suggestion">WEAR   /   {outfits[point.suit].name.toUpperCase()}</div>
            <div id="map-box" vacuus-interactive="">
                <TacticalMap id="trail" label="Northern range" {...geometry} pins={routes}
                    selected={point.id} onSelect={id=>pick(routes.findIndex(s=>s.id===id))}
                    pointerScale={scale} camera={camera} onChange={update}/>
                <svg id="waypoint" src="waypoint.svg" aria-hidden="true"
                    style={{transform:'translate('+(x-21)+'px, '+(y-64)+'px)'}}/>
                <div id="zoom">{Math.round(camera.zoom*100)+'%'}</div>
            </div>
            <div key={'details-'+point.id} id="trail-detail" class="overline">{point.difficulty.toUpperCase()}    /    {point.altitude} M    /    {point.time.toUpperCase()}</div>
            <button id="plot" class="gold" onClick={()=>{setRoute(target); router.back();}}>Track {point.label}</button>
            <button id="return" class="ghost" onClick={router.back}>Cancel</button>
        </FocusGroup>
    </div>;
}

export function Airwaves({small=false}:{small?:boolean}) {
    return <div aria-hidden="true" class={small?'waves small':'waves'}>
        {[6,12,23,9,21,35,15,7,30,17,28,12,8,15,24,7,20,38,26,15,6,9,18,24,9,4].map((n,i)=>
            <div key={i} class={'wave w'+i%3} style={{height:(small?n*.7:n)+'px'}}/>)}
    </div>;
}

export function Radio({router, route, setRoute, heard}:PathPicker & {heard:()=>void}) {
    const {nodes,alternative} = forecast(route);
    return <div id="comms" class="modal-panel enter">
        <div class="portrait-light"/>
        <img id="pilot" src="../Northbound/pilot.png" alt=""/>
        <div id="band">
            <div class="overline">RADIO    /    148.2 MHZ</div>
            <Airwaves/>
            <FocusGroup id="transmission" ids={['voice-shortcut','voice-weather','voice-copy','voice-track','voice-advance','hang-up']}
                explicitOnly links={{
                    'voice-advance':{down:'hang-up'}, 'voice-track':{down:'hang-up'},
                    'voice-copy':{down:'hang-up'}, 'voice-weather':{down:'hang-up'},
                }}>
                <BranchingDialogue id="voice" start="request" nodes={nodes} speed={36} skipLabel="Skip transmission"
                    confirm={{keys:{Gamepad_FaceButton_Bottom:confirmKey}}}
                    onHistory={heard} onEnd={history=>{
                        if(history[history.length-1]?.choice==='track') setRoute(alternative);
                        router.back();
                    }}/>
                <button id="hang-up" class="quiet" onClick={router.back} onkeydown={e=>{
                    if (e.keyIdentifier!==91) return;
                    const doc = document as unknown as VaCuusDocument;
                    for(const id of ['advance','copy','track','weather']) {
                        if(doc.getElementById('voice-'+id)?.focus({focusVisible:true})) {e.preventDefault();break;}
                    }
                }}>End call</button>
            </FocusGroup>
        </div>
    </div>;
}

export function SupplyCrate({progress=0}:{progress?:number}) {
    return <div class="crate" aria-hidden="true">
        <svg src="crate.svg"/>
        {progress<1 && <svg class="lid" src="lid.svg" style={{transform:'translateY('+(-23*progress)+'%) rotate('+(progress*-22)+'deg)',...(progress>0?{opacity:String(Math.max(0,1-progress*1.38))}:{})}}/>}
    </div>;
}

export function Cache({router,claimed,award}:Modal & {claimed:boolean; award:()=>void}) {
    const [replay] = useState(claimed);
    const [opened, start] = useState(claimed);
    const reduced = usePlayerPreferences().reducedMotion;
    const [revealed, reveal] = useState(claimed);
    return <div id="drop" class="enter">
        <div class="aura"/>
        <div class="overline">{revealed?'ADDED TO YOUR PACK':'BEACON 07    /    SUPPLY DROP'}</div>
        <div class="headline">{revealed?'STAR SHARDS':'SUMMIT CACHE'}</div>
        <div class="chest">
            <Timeline key={Number(opened)} skip={replay} steps={opened ? [
                {id:'brace',duration:180,to:0,easing:'smooth'},
                {id:'lift',duration:340,to:1,easing:'out'},
            ] : []} onStep={id=>{if(id==='lift' && !replay){reveal(true);award();}}}>
                {({id,progress,value})=><div class="inside" style={{transform:'translateX('+(id==='brace' ? 5*Math.sin(progress*22) : 0)+'px)'}}>
                    <SupplyCrate progress={value}/>
                    {revealed && <div id="prize" style={{transform:'translateY('+(-130*value)+'px) scale('+(.45+value*.55)+')'}}>
                        <svg src="shard.svg" aria-hidden="true"/>
                        <div id="amount">+{reward}</div>
                    </div>}
                </div>}
            </Timeline>
            {revealed && !reduced && !replay && <ParticleBurst id="sparkles" seed={728} count={84} duration={1700} gravity={675} power={705}
                colors={['#fffda5','#ffad4c','#ffffff','#76fff2','#ac93ff']}/>}
        </div>
        <FocusGroup id="chest-actions" ids={['unseal','leave']} columns={2} wrap>
            <button class="gold" id="unseal" onClick={()=>{
                if (!opened) start(true);
                else if (revealed) router.back();
            }}>{revealed?'Continue':opened?'Opening...':'Open cache'}</button>
            {!opened && <button class="ghost" id="leave" onClick={router.back}>Later</button>}
        </FocusGroup>
    </div>;
}

export function Wheel({router,scale,next}:Modal & {scale:number; next:()=>void}) {
    return <div id="radial" class="enter" vacuus-interactive="">
        <div class="headline">QUICK MENU</div>
        <RadialMenu id="wheel" size={566} items={actions} pointerScale={scale}
            onCancel={router.back} onSelect={name=>{
                if(name==='outfit'){next();router.back();}
                else router.replace(name);
            }}/>
        <button id="close-wheel" class="ghost" onClick={router.back}>Back</button>
    </div>;
}
