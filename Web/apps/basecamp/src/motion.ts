// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { useLayoutEffect, useRef, useState } from '@vacuus/preact';
import { usePlayerPreferences } from '@vacuus/preact/game';

// A second click retargets from the displayed pose. Input steps accumulate against
// the destination so quick double taps still move two full steps.
export function useMotion<T extends Record<string,number>>(initial:T) {
    const {reducedMotion} = usePlayerPreferences();
    const [value, show] = useState(initial);
    const position = useRef(initial);
    const target = useRef(initial);
    const frame = useRef<number|null>(null);
    function stop() {
        if (frame.current!==null) cancelAnimationFrame(frame.current);
        frame.current = null;
    }
    function display(next:T) {
        position.current = next;
        show(next);
    }
    function move(next:T, duration=400) {
        stop();
        target.current = next;
        if (reducedMotion || duration<=0) return display(next);
        const from = position.current;
        let start:number|undefined;
        function tick(now:number) {
            start ??= now;
            const t = Math.max(0,(now-start)/duration);
            if (t>=1) {
                frame.current = null;
                return display(next);
            }
            const f = t*t*(3-2*t);
            const pose = {...from};
            for (const k in pose) pose[k] = (from[k]+(next[k]-from[k])*f) as T[typeof k];
            display(pose);
            frame.current = requestAnimationFrame(tick);
        }
        frame.current = requestAnimationFrame(tick);
    }
    useLayoutEffect(()=>{
        if (reducedMotion) display(target.current);
        return stop;
    },[reducedMotion]);
    return {value,position,target,move};
}
