// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { h, useLayoutEffect, useRef, useState } from './index.js';
import { graphemeEnds } from './graphemes';

export type RevealReason = 'complete' | 'skipped' | 'instant';
export type TypewriterProps = {
	id: string;
	text: string;
	/** Extended grapheme clusters per second. Zero displays the whole line. */
	speed?: number;
	/** Reveal the current line immediately. Reset when advancing to the next line. */
	skip?: boolean;
	/** Bind to the game's instant text or reduced motion preference. */
	instant?: boolean;
	onComplete?: (reason: RevealReason) => void;
};

function Line({id, text, speed = 32, skip = false, instant = false, onComplete}: TypewriterProps) {
	const [ends] = useState(() => graphemeEnds(text));
	const [cursor, setCursor] = useState(0);
	const notified = useRef(false);
	const immediate = instant || !Number.isFinite(speed) || speed <= 0;
	const done = skip || immediate || cursor >= ends.length || notified.current;

	useLayoutEffect(() => {
		if (done) {
			if (!notified.current) {
				notified.current = true;
				onComplete?.(immediate ? 'instant' : skip ? 'skipped' : 'complete');
			}
			return;
		}

		// Work in the facade's frame clock. A slow frame can reveal several clusters,
		// while a fast frame that crosses no boundary performs no DOM update.
		let start: number | undefined;
		let last = cursor;
		let frame: number;
		let active = true;
		function tick(now: number) {
			if (!active) return;
			start ??= now;
			const count = Math.min(ends.length, cursor + 1 + Math.floor(Math.max(0, now - start) * speed / 1000));
			if (count > last) {
				last = count;
				setCursor(count);
			}
			if (last < ends.length) frame = requestAnimationFrame(tick);
		}
		frame = requestAnimationFrame(tick);
		return () => {
			active = false;
			cancelAnimationFrame(frame);
		};
	}, [done, speed]);

	// The accessible name stays complete while the visible text changes. Text
	// children also keep player-supplied markup and model expressions literal.
	return <div class="vc-typewriter" id={id} role="status" aria-label={text} aria-live="polite" aria-atomic="true">
		<span aria-hidden="true">{done ? text : cursor ? text.slice(0, ends[cursor - 1]) : ''}</span>
	</div>;
}

export function Typewriter(props: TypewriterProps) {
	// Replacing a line cancels the previous frame before revealing the new text.
	return <Line key={props.text} {...props} />;
}
