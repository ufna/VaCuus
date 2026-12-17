// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useRef, useState } from './index.js';
import { Dialogue, type DialogueChoice, type DialogueProps } from './dialogue';
import { FocusGroup, afterLayout, focusId } from './focus';
import { plainText } from './rich-text';

export type DialogueNode = Pick<DialogueProps, 'speaker' | 'portrait' | 'text'> & {
	voice?: string; next?: string; choices?: readonly (DialogueChoice & {next?: string})[];
};
export type DialogueHistoryEntry = {
	id: string; speaker: string; text: string; choice?: string; reply?: string;
};
export type BranchingDialogueProps = Pick<DialogueProps,
	'id' | 'speed' | 'instant' | 'skip' | 'confirm' | 'skipLabel' | 'nextLabel'> & {
	start: string; nodes: Readonly<Record<string, DialogueNode>>; autoFocus?: boolean;
	showHistory?: boolean; historyLimit?: number;
	onVoiceStart?: (voice: string, id: string) => void;
	onVoiceStop?: (voice: string, id: string) => void;
	onHistory?: (history: readonly DialogueHistoryEntry[]) => void;
	onEnd?: (history: readonly DialogueHistoryEntry[]) => void;
};

function Conversation(props: BranchingDialogueProps) {
	const {id, nodes, start, showHistory, historyLimit = 50, autoFocus = true, onEnd, onHistory} = props;
	const [{line, visit, history}, setState] = useState<{
		line?: string; visit: number; history: DialogueHistoryEntry[];
	}>({line:start,visit:0,history:[]});
	const [revealed, setRevealed] = useState(-1);
	const advanced = useRef(-1);
	const log = useRef<HTMLDivElement>(null);
	const has = (name: string) => Object.prototype.hasOwnProperty.call(nodes,name);
	if (line !== undefined && !has(line)) throw new Error('Undefined dialogue node '+line);
	const node = line === undefined ? undefined : nodes[line];
	const choices = node?.choices ?? [];
	const ids = choices.map(choice => id+'-'+choice.id);
	if (new Set(ids).size !== ids.length) throw new Error('Duplicate dialogue choice in '+line);
	const choosing = revealed === visit && choices.length > 0;
	const controls = choosing ? ids : [id+'-advance'];
	const initial = choosing ? ids.find((_,i) => !choices[i].disabled) : controls[0];
	const limit = Number.isFinite(historyLimit) ? Math.max(0,Math.floor(historyLimit)) : 50;
	const visible = limit ? history.slice(-limit) : [];

	useLayoutEffect(() => {
		const cue = node?.voice;
		if (cue && line !== undefined) {
			// Pair a cue with the player that started it, even if a parent
			// supplies different callback closures during the same visit.
			props.onVoiceStart?.(cue,line);
			return () => props.onVoiceStop?.(cue,line);
		}
	}, [visit, node?.voice]);
	useLayoutEffect(() => {
		if (line !== undefined && autoFocus && initial) return afterLayout(() => focusId(initial));
	}, [initial, visit, autoFocus]);
	useLayoutEffect(() => {
		if (visit) onHistory?.(visible);
		if (line === undefined) onEnd?.(visible);
	}, [visit]);
	useLayoutEffect(() => {
		if (showHistory && visible.length) return afterLayout(() => {
			if (log.current) log.current.scrollTop = Number.MAX_SAFE_INTEGER;
		});
	}, [visit,showHistory,limit]);

	function advance(choiceId?: string) {
		// Native input can deliver another activation before Preact has removed
		// this reply. Only the first one can consume the current visit.
		if (!node || line === undefined || advanced.current >= visit) return;
		const choice = choices.find(c => c.id === choiceId);
		if (choices.length && (!choice || choice.disabled)) return;
		const next = choice ? choice.next : node.next;
		if (next !== undefined && !has(next)) throw new Error('Undefined dialogue node '+next);
		advanced.current = visit;
		const entry = {id:line, speaker:node.speaker, text:plainText(node.text), choice:choiceId, reply:choice?.label};
		setState({line:next,visit:visit+1,history:limit ? [...history,entry].slice(-limit) : []});
	}
	return <div class="vc-conversation" id={id+'-conversation'}>
		{node && <FocusGroup id={id+'-controls'} ids={controls}>
			<Dialogue key={visit} id={id} lineId={String(visit)} speaker={node.speaker} portrait={node.portrait}
				text={node.text} choices={choices} onSelect={advance} onComplete={() => setRevealed(visit)}
				instant={props.instant} speed={props.speed} skip={props.skip} confirm={props.confirm}
				skipLabel={props.skipLabel} nextLabel={props.nextLabel}/>
		</FocusGroup>}
		{showHistory && !!visible.length && <div ref={log} class="vc-history" id={id+'-history'} role="log">
			{visible.map((entry,i) => <div key={visit-visible.length+i} class="vc-history-line">
				<span class="vc-history-speaker">{entry.speaker}</span>{entry.text}
				{entry.reply && <div class="vc-history-reply">{entry.reply}</div>}
			</div>)}
		</div>}
	</div>;
}

export function BranchingDialogue(props: BranchingDialogueProps) {
	return <Conversation key={JSON.stringify([props.id,props.start])} {...props}/>;
}
