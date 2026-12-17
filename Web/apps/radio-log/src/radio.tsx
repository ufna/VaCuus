// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, render, useLayoutEffect, useState } from '@vacuus/preact';
import { Typewriter, InputPrompt } from '@vacuus/preact/game';

const transmissions = [
	'The storm has cleared, Scout. Take the east ridge. I can see the cable car from here.',
	'See the lights above the glacier? That’s the observatory. Follow the blue markers across the ice.',
	'You made it! The last car leaves in five minutes. I’ll save you a seat by the window.',
];
const bindings = {keyboard: 'Enter', gamepad: 'Gamepad_FaceButton_Bottom', touch: 'Touch1'};

function RadioLog() {
	const [index, setIndex] = useState(0);
	const [skip, setSkip] = useState(false);
	const [complete, setComplete] = useState(false);
	const [instant, setInstant] = useState(false);
	const action = !complete ? 'Skip' : index < transmissions.length - 1 ? 'Next' : 'Replay';

	function advance() {
		if (!complete) {
			setSkip(true);
			return;
		}
		setComplete(false);
		setSkip(false);
		setIndex((index + 1) % transmissions.length);
	}

	// Leave Enter and the game's mapped confirm action to the native button.
	// The engine checks computed tab-index after the first layout pass.
	useLayoutEffect(() => {
		let frame = requestAnimationFrame(() => {
			frame = requestAnimationFrame(() => document!.getElementById('radio-next')?.focus());
		});
		return () => cancelAnimationFrame(frame);
	}, []);

	return <div id="receiver">
		<svg id="screen" src="receiver.svg" aria-hidden="true"/>
		<div id="call-sign">MIRA</div>
		<div id="role">Expedition lead</div>
		<div id="page">0{index + 1} / 0{transmissions.length}</div>
		<Typewriter id="radio-line" text={transmissions[index]} speed={23} skip={skip}
			instant={instant} onComplete={() => setComplete(true)}/>
		<button id="radio-next" aria-label={action} onClick={advance}>
			<InputPrompt id="radio-key" label={action} bindings={bindings}/>
		</button>
		<button id="radio-instant" class={instant ? 'enabled' : ''}
			aria-label={instant ? 'Disable instant text' : 'Enable instant text'}
			aria-pressed={String(instant)} onClick={() => setInstant(!instant)}>
			<span class="indicator" aria-hidden="true"/><span>Instant text</span>
		</button>
	</div>;
}

const mount = document!.getElementById('mount')!;
render(<RadioLog/>, mount);
vacuus.onUnload = () => render(null, mount);
