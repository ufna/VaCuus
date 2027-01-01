// Copyright 2027 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, render, useState } from '@vacuus/preact';
import { DepthStack, FocusGroup, Layer, MotionButton, PlayerUI, Spring, Timeline, useViewport } from '@vacuus/preact/game';

const kit = [
    {id:'shard', name:'Frost shard', stat:'Ice resistance', bonus:'+40%', effect:'ice', rect:'1024 0 512 512'},
    {id:'core', name:'Power core', stat:'Heat output', bonus:'+65%', effect:'ember', rect:'512 0 512 512'},
    {id:'dial', name:'Solar compass', stat:'Scan range', bonus:'+80m', effect:'gold-sparks', rect:'0 0 512 512'},
] as const;
const ids = [...kit.map(item => item.id), 'layers', 'motion'];
const atlas = '../Northbound/gear.png';

type Art = {preview:number; pulse:number};

function Chassis() {
    return <div class="surface" aria-hidden="true">
        <svg class="disc" src="chassis.svg"/>
        <svg class="disc rotor" src="../MaterialLab/dial.svg" data-layout-ignore=""/>
    </div>;
}

function Lens() {
    return <div class="surface" aria-hidden="true">
        <div class="aura"/>
        <svg class="disc" src="lens.svg"/>
        <svg class="disc sweep" src="reticle.svg" data-layout-ignore=""/>
    </div>;
}

function Payload({preview,pulse}:Art) {
    return <div class="surface" aria-hidden="true">
        <div id="carrier">
            {kit.map((item, i) => <img key={item.id} id={'art-'+item.id}
                class={i === preview ? 'art shown' : 'art'} src={atlas} rect={item.rect} alt=""/>)}
        </div>
        {pulse > 0 && <Timeline key={pulse} steps={[{id:'lock',duration:580,to:1,easing:'out'}]}>
            {({value,done}) => done ? null : <svg id="pulse" class="disc" src="reticle.svg"
                data-layout-ignore="" style={{transform:'scale(' + (.33 + value * .91) + ')',
                    opacity:String(1 - value * value)}}/>}
        </Timeline>}
    </div>;
}

function Projection({preview, spread, pulse}:Art & {spread:number}) {
    const depth = 28 + spread * 215;
    return <DepthStack id="projection" perspective={1550} yaw={-8-spread*45} pitch={3+spread*4} parallax={3}>
        <Layer id="chassis" depth={-depth}><Chassis/></Layer>
        <Layer id="lens" depth={0}><Lens/></Layer>
        <Layer id="payload" depth={depth} facing={.27}><Payload preview={preview} pulse={pulse}/></Layer>
    </DepthStack>;
}

type State = {preview:number; equipped:number; expanded:boolean; quiet:boolean; native?:boolean};

function Controls({preview, equipped, expanded, quiet, native, inspect, confirm, expand, calm}:State & {
    inspect:(index:number)=>void; confirm:(index:number)=>void; expand:(on:boolean)=>void; calm:(on:boolean)=>void;
}) {
    return <div id="choices">
        {kit.map((gear,i) => <MotionButton key={gear.id} id={gear.id} class={'slot ' + gear.id +
            (preview === i ? ' hot' : '') + (equipped === i ? ' fitted' : '')}
            style={{top:(i*136) + 'px'}} label={'Equip ' + gear.name + ', ' + gear.stat + ' ' + gear.bonus}
            measureId={100+i} pressed={i === equipped} onFocus={()=>inspect(i)}
            onMouseOver={()=>document!.getElementById(gear.id)?.focus()} onClick={()=>confirm(i)}
            hover="slide" focus="none" particles={native ? undefined : gear.effect} origin={[.9,.5]}>
            <div class="face">
                <div class="rail"/>
                <img class="icon" src={atlas} rect={gear.rect} alt=""/>
                <div class="gear">{gear.name.toUpperCase()}</div>
                <div class="stat">{gear.stat} <span>{gear.bonus}</span></div>
                {equipped === i ? <svg class="check" src="check.svg" aria-hidden="true"/> :
                    <div class="index">0{i+1}</div>}
            </div>
        </MotionButton>)}
        <button id="layers" class="switch" vacuus-measure="103" aria-label="Inspect separate layers" aria-pressed={expanded}
            onClick={()=>expand(!expanded)}>{expanded ? 'COLLAPSE' : 'LAYERS'}</button>
        <button id="motion" class="switch" vacuus-measure="104" aria-pressed={!quiet} aria-label="Interface effects"
            onClick={()=>calm(!quiet)}>{quiet ? 'FX OFF' : 'FX ON'}</button>
    </div>;
}

function Relay() {
    const view = useViewport();
    const scale = Math.min(view.width / 1600, view.height / 900);
    const [preview, show] = useState(0);
    const [equipped, equip] = useState(0);
    const [expanded, expand] = useState(false);
    const [quiet, calm] = useState(false);
    const [pulse, fire] = useState(0);
    const item = kit[preview];
    function inspect(i:number) {
        show(i);
        expand(i !== equipped);
    }
    function confirm(i:number) {
        show(i);
        equip(i);
        expand(false);
        if (!quiet) fire(n => n + 1);
    }
    return <PlayerUI id="relay" settings={{reducedMotion:quiet}}>
        <div id="stage" class={(quiet ? 'quiet ' : '') + item.id} style={{
            transform:'translate(' + ((view.width-1600*scale)/2) + 'px,' + ((view.height-900*scale)/2) + 'px) scale(' + scale + ')',
        }}>
            <img class="fill" src="../Northbound/summit.png" alt=""/>
            <div id="shade" class="fill"/>
            <div id="grid" class="fill"/>
            <svg id="crest" src="../Northbound/crest.svg" aria-hidden="true"/>
            <div id="brand">NORTHBOUND</div>
            <div id="section" class="label">EXPEDITION  /  LOADOUT</div>
            <div id="top-rule" class="rule"/>
            <div id="eyebrow" class="label">BASECAMP  /  04</div>
            <div id="title">GEAR <span>RELAY</span></div>
            <div id="hint">Equip one module for the summit push.</div>
            <Spring to={expanded ? 1 : 0} frequency={1.85} damping={.78}>
                {spread => <Projection preview={preview} spread={spread} pulse={quiet ? 0 : pulse}/>}
            </Spring>
            <div id="readout">
                <div id="mode" class="label">{preview === equipped ? 'EQUIPPED' : 'PREVIEW'}</div>
                <div id="name">{item.name.toUpperCase()}</div>
            </div>
            <FocusGroup id="controls" ids={ids} initial="shard" wrap>
                <Controls preview={preview} equipped={equipped} expanded={expanded} quiet={quiet}
                    inspect={inspect} confirm={confirm} expand={expand} calm={flag=>{fire(0); calm(flag);}}/>
            </FocusGroup>
            <div id="bottom-rule" class="rule"/>
            <div id="browse" class="legend"><span>UP / DOWN</span>   Browse</div>
            <div id="confirm" class="legend"><span>ENTER</span>   Equip</div>
            <div id="status" class="label" aria-live="polite">ACTIVE   /   {kit[equipped].name.toUpperCase()}</div>
        </div>
    </PlayerUI>;
}

function Instructions({preview,equipped,native,quiet}:State) {
    const {width,height} = useViewport();
    const scale = Math.min(width/1600,height/900);
    return <div id="stage" class={kit[preview].id} style={{
        transform:'translate('+(width-1600*scale)/2+'px,'+(height-900*scale)/2+'px) scale('+scale+')'}}>
        <div class="fill" id="vignette"/>
        <svg id="crest" src="../Northbound/crest.svg" aria-hidden="true"/>
        <div id="brand">NORTHBOUND</div>
        <div id="section" class="label">FJORD  /  FIELD STATION</div>
        <div id="fx-label" class="label">{quiet ? 'FX OFF' : native ? 'NIAGARA   /   ONLINE' : 'UI PARTICLES'}</div>
        <div id="bottom-rule" class="rule"/>
        <div id="browse" class="legend"><span>UP / DOWN</span>   Inspect</div>
        <div id="confirm" class="legend"><span>ENTER</span>   Equip</div>
        <div id="status" class="label">{preview === equipped ? 'ACTIVE' : 'PREVIEW'}   /   {kit[preview].name.toUpperCase()}</div>
    </div>;
}

const mount = document!.getElementById('mount')!;
const part = mount.getAttribute('data-part');
if (!part) render(<Relay/>, mount);
else {
    const host = vacuus as typeof vacuus & {focusModule?:(index:number)=>void; syncRelay?:(preview:number, equipped:number, expanded:boolean,
        quiet:boolean, native:boolean, pulse:number)=>void};
    host.syncRelay = (preview,equipped,expanded,quiet,native,pulse)=>{
        const state = {preview,equipped,expanded,quiet,native};
        render(<PlayerUI id="relay" settings={{reducedMotion:quiet}}>
            <div id="world" class={(quiet ? 'quiet ' : '') + kit[preview].id}>
                {part === 'world' ? <Instructions {...state}/> :
                 part === 'chassis' ? <Chassis/> :
                 part === 'lens' ? <Lens/> :
                 part === 'payload' ? <Payload preview={preview} pulse={quiet ? 0 : pulse}/> :
                 <div id="dock">
                    <div id="dock-label" class="label">MODULE SELECT  /  03</div>
                    <div id="dock-title">GEAR <span>RELAY</span></div>
                    <Controls {...state}
                        inspect={i=>vacuus.emit('relay',{preview:i})} confirm={i=>vacuus.emit('relay',{equip:i})}
                        expand={layers=>vacuus.emit('relay',{layers})} calm={flag=>vacuus.emit('relay',{quiet:flag})}/>
                 </div>}
            </div>
        </PlayerUI>,mount);
    };
    if (part === 'dock') host.focusModule = index=>document!.getElementById(kit[index].id)?.focus();
    host.syncRelay(0,0,false,false,false,0);
}
vacuus.onUnload = () => render(null,mount);
