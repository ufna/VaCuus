// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useState } from './index.js';
import { PromptButton, type InputPromptProps } from './input-prompt';
import { Typewriter, type RevealReason } from './typewriter';
import { RichText, plainText, type DialogueText } from './rich-text';

export type SubtitleCue = {
	id: string; start: number; end: number; text: DialogueText; speaker?: string; sound?: boolean;
};

// Use the game's media clock so seeking, pause, slow motion and overlapping
// speakers work without maintaining a second playback timer in JavaScript.
export function Subtitles({id, cues, time, enabled = true, sounds = true, limit = 3}: {
	id: string; cues: readonly SubtitleCue[]; time: number; enabled?: boolean; sounds?: boolean; limit?: number;
}) {
	const n = Math.floor(limit);
	if (!enabled || !(n > 0) || !Number.isFinite(time)) return null;
	const active = cues.filter(cue => (sounds || !cue.sound) && cue.start <= time && time < cue.end)
		.sort((a,b) => a.start - b.start).slice(-n);
	if (!active.length) return null;
	return <div class="vc-subtitles" role="status" aria-live="polite" id={id}>
		{active.map(cue => {
			const prefix = cue.speaker ? cue.speaker + ' / ' : '';
			const label = prefix + plainText(cue.text);
			return <div id={id + '-' + cue.id} key={cue.id} aria-label={label}
				class={cue.sound ? 'vc-subtitle vc-sound' : 'vc-subtitle'}>
				{prefix && <span class="vc-speaker">{prefix}</span>}
				{cue.sound && '['}<RichText text={cue.text}/>{cue.sound && ']'}
			</div>;
		})}
	</div>;
}

export type DialogueChoice = {id: string; label: string; disabled?: boolean};
export type DialogueProps = {
	id: string; lineId: string; speaker: string; text: DialogueText; portrait?: string;
	speed?: number; instant?: boolean; skip?: boolean;
	choices?: readonly DialogueChoice[]; onSelect: (choice?: string) => void;
	onComplete?: (reason: RevealReason) => void;
	confirm?: Omit<InputPromptProps, 'label' | 'id'>;
	skipLabel?: string; nextLabel?: string;
};

function Exchange({id, speaker, text, portrait, speed, instant, choices, onSelect, onComplete, confirm,
	skip, skipLabel = 'Skip', nextLabel = 'Next'}: DialogueProps) {
	const [done, finish] = useState(false);
	const [reveal, setReveal] = useState(false);
	const canChoose = done && !!choices?.length;
	const bindings = {keyboard: 'Enter', gamepad: 'Gamepad_FaceButton_Bottom', touch: 'Touch1'};
	return <div id={id} class="vc-dialogue">
		{portrait && (portrait.toLowerCase().endsWith('.svg')
			? <svg class="vc-portrait" src={portrait} aria-hidden="true"/>
			: <img class="vc-portrait" src={portrait} alt=""/>)}
		<div class="vc-speaker">{speaker}</div>
		<Typewriter id={id + '-line'} text={text} speed={speed} instant={instant} skip={skip || reveal}
			onComplete={reason => { finish(true); onComplete?.(reason); }}/>
		<div class="vc-replies">
			{canChoose ? choices!.map(choice => <button key={choice.id} id={id + '-' + choice.id}
				class="vc-action" disabled={choice.disabled || undefined} aria-label={choice.label}
				onClick={choice.disabled ? undefined : () => onSelect(choice.id)}>{choice.label}</button>)
				: <PromptButton bindings={bindings} {...confirm} id={id + '-advance'} label={done ? nextLabel : skipLabel}
					onPress={() => done ? onSelect() : setReveal(true)}/>}
		</div>
	</div>;
}

export function Dialogue(props: DialogueProps) {
	return <Exchange key={JSON.stringify([props.lineId, plainText(props.text)])} {...props}/>;
}
