// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import {useLayoutEffect, useRef, useState} from '@vacuus/preact';
import {decode, defaults, encode, settingsReply, type Options, type Progress} from './model';

const api = vacuus as VaCuusHost & {
    expeditionReady?: (scene: boolean, media: boolean, platform?: string) => void;
    expeditionSettings?: (data: string) => void;
    expeditionSave?: (slot: number, data: string, ok: boolean) => void;
};
type Entry = {progress: Progress | null; busy: boolean; error?: string};
type Op = 'preview' | 'apply' | 'confirm' | 'revert';

export function useBridge() {
    const [native, setNative] = useState(false);
    const [web, setWeb] = useState(false);
    const [scene, setScene] = useState(false);
    const [media, setMedia] = useState(false);
    const [slots, update] = useState<Entry[]>(() => [0, 1, 2].map(() => ({progress: null, busy: false})));
    const [draft, setDraft] = useState<Options>(defaults);
    const [message, setMessage] = useState('');
    const [pending, hold] = useState(false);
    const [remaining, seconds] = useState(15);
    const [feedback, report] = useState('');
    const confirmed = useRef(defaults);
    const outstanding = useRef<Op[]>([]);
    const dirty = useRef(false);
    const writes = useRef(new Set<number>());

    useLayoutEffect(() => {
        api.expeditionReady = (live, video, platform) => {
            setWeb(platform === 'Wasm');
            setNative(true);
            setScene(!!live);
            setMedia(!!video);
        };
        api.expeditionSettings = (data) => {
            const response = settingsReply(data);
            if (!response) {
                setMessage('Invalid settings response');
                return;
            }
            const {ok, pending: wait, options} = response;
            const requested = outstanding.current.shift();
            // Every live adjustment gets a reply. Avoid replaying an older preview
            // over a newer change or a user-initiated revert.
            if (requested && outstanding.current.length) return;
            hold(!!wait);
            if (!ok) {
                setMessage('Settings unavailable');
                setDraft(confirmed.current);
                dirty.current = false;
            } else if (requested !== 'preview' || wait) {
                setDraft(options);
                if (!wait) {
                    confirmed.current = options;
                    dirty.current = false;
                }
                setMessage(
                    wait
                        ? 'Keep these settings?'
                        : requested === 'confirm'
                          ? 'Settings saved'
                          : requested === 'revert'
                            ? 'Changes reverted'
                            : ''
                );
            }
        };
        api.expeditionSave = (slot, data, ok) => {
            if (!Number.isInteger(slot) || slot < 0 || slot >= 3) return;
            const requested = writes.current.delete(slot);
            const progress = ok && data ? decode(data) : null;
            const error = !ok ? 'Storage unavailable' : data && !progress ? 'Unreadable save' : undefined;
            update((old) =>
                old.map((e, i) => (slot === i ? {busy: false, progress: error ? e.progress : progress, error} : e))
            );
            if (requested) report(error ?? 'Saved in slot ' + (slot + 1));
        };
        return () => {
            delete api.expeditionReady;
            delete api.expeditionSettings;
            delete api.expeditionSave;
            if (dirty.current) api.emit('settings', {op: 'revert', ...confirmed.current});
        };
    }, []);

    function write(index: number, p: Progress) {
        if (writes.current.has(index)) return;
        if (!native) {
            update((old) => old.map((s, i) => (index === i ? {progress: p, busy: false} : s)));
            report('Saved in memory / Slot ' + (index + 1));
            return;
        }
        writes.current.add(index);
        update((old) => old.map((s, i) => (index === i ? {...s, busy: true} : s)));
        report('Saving...');
        if (!api.emit('save', {slot: index, data: encode(p)})) api.expeditionSave?.(index, '', false);
    }
    function send(op: Op, value: Options) {
        if (native) {
            outstanding.current.push(op);
            if (!api.emit('settings', {op, ...value})) {
                outstanding.current.pop();
                setMessage('Game busy. Try again.');
                return false;
            }
        }
        return true;
    }
    function adjust(patch: Partial<Options>) {
        if (pending) return;
        const next = {...draft, ...patch};
        dirty.current = true;
        setDraft(next);
        setMessage('');
        if ('volume' in patch || 'haptics' in patch) send('preview', next);
    }
    function revert() {
        if (native && dirty.current && !send('revert', confirmed.current)) return false;
        hold(false);
        setDraft(confirmed.current);
        dirty.current = false;
        setMessage('Changes reverted');
        return true;
    }
    function apply() {
        if (!pending) {
            dirty.current = true;
            if (send('apply', draft)) {
                hold(true);
                seconds(15);
                setMessage('Keep these settings?');
            }
        } else if (send('confirm', draft) && !native) {
            hold(false);
            confirmed.current = draft;
            dirty.current = false;
            setMessage('Settings saved in memory');
        }
    }
    useLayoutEffect(() => {
        if (!pending) return;
        let n = 15;
        seconds(n);
        const timer = setInterval(() => {
            n--;
            seconds(Math.max(n, 0));
            if (n <= 0) {
                clearInterval(timer);
                if (!native) revert();
            }
        }, 1000);
        return () => clearInterval(timer);
    }, [pending, native]);

    return {
        native,
        web,
        scene,
        media,
        slots,
        write,
        feedback,
        report,
        draft,
        message,
        pending,
        remaining,
        adjust,
        apply,
        revert,
        leave: () => !dirty.current || revert(),
    };
}
export type Bridge = ReturnType<typeof useBridge>;
