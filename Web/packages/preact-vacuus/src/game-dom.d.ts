// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import 'preact';

// The facade exposes RmlUi events and loads SVG files via src. Lowercase
// props opt into the host event shape without changing Preact's browser types.
declare module 'preact' {
	interface PartialImgHTMLAttributes<T extends EventTarget> {
		/** RmlUi atlas coordinates in source pixels, in the order x y width height. */
		rect?: string;
	}
	interface SVGAttributes<Target extends EventTarget = SVGElement> {
		src?: string;
	}
	interface PreactDOMAttributes {
		onclick?: (event: VaCuusEvent) => void;
		onchange?: (event: VaCuusEvent) => void;
		onkeydown?: (event: VaCuusEvent) => void;
		onvacuusback?: (event: VaCuusEvent) => void;
		onmousemove?: (event: VaCuusEvent) => void;
		onmousedown?: (event: VaCuusEvent) => void;
		onmouseup?: (event: VaCuusEvent) => void;
		onmouseout?: (event: VaCuusEvent) => void;
		onmousescroll?: (event: VaCuusEvent) => void;
		ondragout?: (event: VaCuusEvent) => void;
		ondragdrop?: (event: VaCuusEvent) => void;
	}
}
