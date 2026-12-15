// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { h, useLayoutEffect, useState } from './index.js';

export type InputDevice = 'keyboard' | 'gamepad' | 'touch';
export type PromptBinding = string | {
	/** Unreal key name. Unknown names render as text. */
	key: string;
	caption?: string;
	/** Spoken name, separate from the compact keycap caption. */
	name?: string;
	/** Custom SVG path, relative to the document. */
	icon?: string;
};
export type InputPromptProps = {
	id: string;
	label: string;
	bindings: { keyboard: PromptBinding; gamepad?: PromptBinding; touch?: PromptBinding };
	/** Omit to follow the current device. */
	device?: InputDevice;
};

function isDevice(device: unknown): device is InputDevice {
	return device === 'keyboard' || device === 'gamepad' || device === 'touch';
}

function currentDevice(): InputDevice {
	const device = typeof vacuus === 'undefined' ? undefined : vacuus.inputDevice?.();
	return isDevice(device) ? device : 'keyboard';
}

export function useInputDevice(override?: InputDevice): InputDevice {
	const [device, setDevice] = useState<InputDevice>(() => override ?? currentDevice());
	useLayoutEffect(() => {
		if (override || typeof vacuus === 'undefined') return;
		const unsubscribe = vacuus.onInputDeviceChange?.((next: InputDevice) => {
			if (isDevice(next)) setDevice(next);
		});
		// Re-read after subscribing, including when a fixed device is released.
		setDevice(currentDevice());
		return unsubscribe;
	}, [override]);
	return override ?? device;
}

type Keycap = [caption: string, name: string, style?: string];
const keycaps: Record<string, Keycap> = {
	SpaceBar: ['Space', 'Space bar'],
	Escape: ['Esc', 'Escape'],
	LeftShift: ['Shift', 'Left Shift'],
	RightShift: ['Shift', 'Right Shift'],
	LeftControl: ['Ctrl', 'Left Control'],
	RightControl: ['Ctrl', 'Right Control'],
	LeftMouseButton: ['LMB', 'Left mouse button', 'mouse'],
	MiddleMouseButton: ['MMB', 'Middle mouse button', 'mouse'],
	RightMouseButton: ['RMB', 'Right mouse button', 'mouse'],
	MouseScrollUp: ['Wheel +', 'Scroll up', 'mouse'],
	MouseScrollDown: ['Wheel -', 'Scroll down', 'mouse'],
	Gamepad_FaceButton_Bottom: ['A', 'Gamepad A', 'south'],
	Gamepad_FaceButton_Right: ['B', 'Gamepad B', 'east'],
	Gamepad_FaceButton_Left: ['X', 'Gamepad X', 'west'],
	Gamepad_FaceButton_Top: ['Y', 'Gamepad Y', 'north'],
	Gamepad_LeftShoulder: ['LB', 'Left bumper'],
	Gamepad_RightShoulder: ['RB', 'Right bumper'],
	Gamepad_LeftTrigger: ['LT', 'Left trigger'],
	Gamepad_RightTrigger: ['RT', 'Right trigger'],
	Gamepad_LeftThumbstick: ['LS', 'Left stick'],
	Gamepad_RightThumbstick: ['RS', 'Right stick'],
	Gamepad_DPad_Up: ['Up', 'D-pad up'],
	Gamepad_DPad_Down: ['Down', 'D-pad down'],
	Gamepad_DPad_Left: ['Left', 'D-pad left'],
	Gamepad_DPad_Right: ['Right', 'D-pad right'],
	Touch1: ['Tap', 'Tap'],
};

export function InputPrompt({id, label, bindings, device}: InputPromptProps) {
	const active = useInputDevice(device);
	const selected = bindings[active] ?? bindings.keyboard;
	const binding = typeof selected === 'string' ? {key: selected} : selected;
	const defaults = Object.prototype.hasOwnProperty.call(keycaps, binding.key) ? keycaps[binding.key] : undefined;
	const caption = binding.caption ?? defaults?.[0] ?? binding.key;
	const name = binding.name ?? binding.caption ?? defaults?.[1] ?? binding.key;
	const style = defaults?.[2];
	const classes = 'vc-keycap' + (style ? ' vc-key-' + style : '');
	return <span id={id} class={'vc-prompt vc-device-' + active} aria-label={label + ', ' + name}>
		{binding.icon
			? <svg key={binding.icon} class="vc-prompt-icon" aria-hidden="true" src={binding.icon} />
			: <span class={classes} aria-hidden="true">{caption}</span>}
		<span class="vc-prompt-label">{label}</span>
	</span>;
}
