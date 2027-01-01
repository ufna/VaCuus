// Copyright 2027 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { createContext, h, useContext, useLayoutEffect, useState } from './index.js';
import type { ComponentChildren } from 'preact';
import { ParticleBurst } from './effects';
import { Spring } from './motion';
import { usePlayerPreferences } from './preferences';

const palettes = {
    'gold-sparks':['#ffd957','#fff','#ff982e'],
    ice:['#56f7ff','#fff','#459fff'],
    ember:['#ff8545','#ffe14e','#fff'],
};
export type MotionButtonProps = {
    id:string; children:ComponentChildren; class?:string; label?:string; disabled?:boolean;
    style?:Record<string,string>; pressed?:boolean; measureId?:number;
    hover?:'lift'|'slide'|'none'; focus?:'glow'|'none'; press?:'spring'|'none';
    particles?:keyof typeof palettes; origin?:[number,number]; onClick?:()=>void;
    onFocus?:()=>void; onMouseOver?:()=>void;
};

function clamp(n:number, lo:number, hi:number, initial = 0) {
    return Number.isFinite(n) ? Math.min(hi, Math.max(lo, n)) : initial;
}

// Keep focus, capture and measurement on the untransformed parent. A keyboard
// activation can start and finish in the same frame and never paint :active.
export function MotionButton({id, children, class:classes = '', label, disabled, style, pressed, measureId,
    hover = 'lift', focus = 'glow', press = 'spring', particles, origin = [.5,.5],
    onClick, onFocus, onMouseOver}:MotionButtonProps) {
    const {reducedMotion} = usePlayerPreferences();
    const [seed, replay] = useState(0);
    useLayoutEffect(() => { if (reducedMotion || disabled) replay(0); }, [reducedMotion, disabled]);
    const active = !disabled && !reducedMotion;
    const kick = active && press === 'spring';
    return <button id={id} class={'vc-motion vc-focus-'+focus+' '+classes+(active ? ' vc-hover-'+hover : ' vc-still')}
        style={style} aria-label={label} aria-pressed={pressed} disabled={disabled || undefined}
        vacuus-measure={measureId} onFocus={onFocus} onMouseOver={onMouseOver}
        onClick={()=>{
            if (disabled) return;
            if (kick || (active && particles)) replay(n=>n+1);
            onClick?.();
        }}>
        <div id={id+'-face'} class="vc-motion-face">
            <div class={'vc-motion-content'+(kick ? ' vc-press' : '')+(kick && seed ? ' vc-kick-'+(seed%2) : '')}>
                {children}
            </div>
        </div>
        {active && seed > 0 && particles && <div class="vc-emitter" aria-hidden="true" style={{
            left:clamp(origin[0],0,1,.5)*100+'%', top:clamp(origin[1],0,1,.5)*100+'%'}}>
            <ParticleBurst id={id+'-sparks'} seed={seed} count={36} duration={820}
                power={525} gravity={960} colors={palettes[particles]}/>
        </div>}
    </button>;
}

const Plane = /* @__PURE__ */ createContext({distance:1400, pitch:0, yaw:0});
export type DepthStackProps = {
    id:string; children:ComponentChildren; perspective?:number; pitch?:number; yaw?:number;
    /** Maximum tilt in degrees, relative to the center of the view. */
    parallax?:number|boolean;
};

export function DepthStack({id,children,perspective = 1400,pitch = 0,yaw = 0,parallax = false}:DepthStackProps) {
    const {reducedMotion} = usePlayerPreferences();
    const tilt = reducedMotion ? 0 : clamp(parallax === true ? 8 : Number(parallax), 0, 30);
    const [pointer, track] = useState({x:0,y:0});
    useLayoutEffect(()=>{
        if (!tilt || typeof document === 'undefined' || !document) return;
        const doc = document as unknown as VaCuusDocument;
        function follow(e:VaCuusEvent) {
            const {width,height} = vacuus.view;
            if (width > 0 && height > 0 && e.mouseX !== undefined && e.mouseY !== undefined)
                track({x:clamp(2*e.mouseX/width-1,-1,1),y:clamp(2*e.mouseY/height-1,-1,1)});
        }
        doc.addEventListener('mousemove',follow);
        return ()=>doc.removeEventListener('mousemove',follow);
    },[tilt]);
    function stack(x:number,y:number) {
        return <Plane.Provider value={{distance:clamp(perspective,1,100000,1400),
            pitch:clamp(pitch-y,-85,85),yaw:clamp(yaw+x,-85,85)}}>
            <div id={id} class="vc-depth">{children}</div>
        </Plane.Provider>;
    }
    if (!tilt) return stack(0,0);
    return <Spring to={pointer.x*tilt}>{x=><Spring to={pointer.y*tilt}>{y=>stack(x,y)}</Spring>}</Spring>;
}

export type LayerProps = {
    id:string; children:ComponentChildren; depth:number;
    /** One rotates with the stack. Zero keeps the artwork facing the viewer on yaw. */
    facing?:number;
};

export function Layer({id,children,depth,facing = 1}:LayerProps) {
    const {distance,pitch,yaw} = useContext(Plane);
    const offset = clamp(depth,-distance,distance*.8);
    const turn = yaw*(clamp(facing,0,1,1)-1);
    return <div id={id} class="vc-layer" style={{transform:'perspective('+distance+'px) rotateY('+yaw+
        'deg) rotateX('+pitch+'deg) translateZ('+offset+'px) rotateY('+turn+'deg)'}}>{children}</div>;
}
