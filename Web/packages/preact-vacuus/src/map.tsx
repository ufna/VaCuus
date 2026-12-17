// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useRef } from './index.js';
import { direction } from './focus';

export type MapCamera = {x:number; y:number; zoom:number};
export type MapPin = {id:string; label:string; x:number; y:number; icon?:string; hidden?:boolean};
export type MapGeometry = {width:number; height:number; worldWidth:number; worldHeight:number};
type MapProps = MapGeometry & {
	id:string; label:string; image:string; camera:MapCamera; pins:readonly MapPin[];
	selected?:string; onSelect?:(id:string)=>void; heading?:number;
};
type Controls = {
	onChange:(next:MapCamera)=>void; pointerScale?:number; zoomInLabel?:string; zoomOutLabel?:string;
};

function clamp(n:number, low:number, high:number) {
	return Math.min(high,Math.max(low,Number.isFinite(n) ? n : (low+high)/2));
}
function dimension(value:number) { return Number.isFinite(value) && value > 0 ? value : 1; }

export function mapProjection(geometry:MapGeometry, camera:MapCamera) {
	const width = dimension(geometry.width), height = dimension(geometry.height);
	const worldWidth = dimension(geometry.worldWidth), worldHeight = dimension(geometry.worldHeight);
	const zoom = clamp(Number.isFinite(camera.zoom) ? camera.zoom : 1,1,8);
	const scale = Math.max(width/worldWidth,height/worldHeight)*zoom;
	const x = clamp(camera.x,width/(2*scale),worldWidth-width/(2*scale));
	const y = clamp(camera.y,height/(2*scale),worldHeight-height/(2*scale));
	const left = width/2 - x*scale, top = height/2 - y*scale;
	return {width,height,worldWidth,worldHeight,scale,left,top,camera:{x,y,zoom}};
}

function MapSurface({props, controls}: {props:MapProps; controls?:Controls}) {
	const {id,label,image,pins,selected,onSelect,heading} = props;
	const {width,height,worldWidth,worldHeight,scale,left,top,camera} = mapProjection(props,props.camera);
	const pan = useRef<{x:number;y:number;camera:MapCamera} | null>(null);
	function update(next: MapCamera) {
		controls?.onChange(mapProjection(props,next).camera);
	}
	function zoom(factor:number) { update({...camera,zoom:camera.zoom*factor}); }
	function begin(e:VaCuusEvent) {
		if (controls && e.button === 0 && e.mouseX !== undefined && e.mouseY !== undefined && e.target === e.currentTarget) {
			pan.current = {x:e.mouseX,y:e.mouseY,camera};
		}
	}
	function move(e:VaCuusEvent) {
		const start = pan.current;
		if (!start || e.mouseX === undefined || e.mouseY === undefined) return;
		const unit = scale * dimension(controls?.pointerScale ?? 1);
		update({...start.camera, x:start.camera.x - (e.mouseX-start.x)/unit, y:start.camera.y - (e.mouseY-start.y)/unit});
	}
	function keyboard(e:VaCuusEvent) {
		const dir = direction(e.keyIdentifier);
		if (!dir || !controls || e.target !== e.currentTarget) return;
		e.preventDefault();
		update({...camera,x:camera.x + (dir === 'left' ? -1 : dir === 'right' ? 1 : 0)*width/scale/5,
			y:camera.y + (dir === 'up' ? -1 : dir === 'down' ? 1 : 0)*height/scale/5});
	}
	function wheel(e:VaCuusEvent) {
		const dy = Number(e.params?.wheel_delta_y);
		if (controls && dy) { e.preventDefault(); zoom(dy > 0 ? .8 : 1.25); }
	}
	// Keep SVG raster size stable during zoom. The viewport clips the scaled image.
	const imageStyle = {left:left+'px',top:top+'px',width:worldWidth*scale/camera.zoom+'px',
		height:worldHeight*scale/camera.zoom+'px',transformOrigin:'0% 0%',transform:'scale('+camera.zoom+')'};
	return <div class={controls ? 'vc-map vc-tactical' : 'vc-map'} id={id} title={label} data-vc-focus={controls ? 'true' : undefined}
		style={{width:width+'px',height:height+'px'}} onkeydown={controls && keyboard} onmousescroll={controls && wheel}
		onmousedown={controls && begin} onmousemove={controls && move}
		onmouseup={controls && (()=> {pan.current = null;})}
		onmouseout={controls && ((e: VaCuusEvent) => {if (e.target === e.currentTarget) pan.current = null;})}>
		{image.toLowerCase().endsWith('.svg') ?
			<svg class="vc-map-image" src={image} aria-hidden="true" style={imageStyle}/> :
			<img class="vc-map-image" src={image} alt="" style={imageStyle}/>}
		{pins.map(pin => {
			if (pin.hidden || !Number.isFinite(pin.x) || !Number.isFinite(pin.y)) return null;
			const x = left + pin.x*scale, y = top + pin.y*scale;
			if (x < 0 || y < 0 || x > width || y > height) return null;
			const attr = {id:id + '-' + pin.id, key:pin.id, 'aria-label':pin.label,
				style:{left:x+'px',top:y+'px'}, class:'vc-pin' + (selected === pin.id ? ' vc-selected' : '')};
			const content = pin.icon ? <svg class="vc-pin-icon" src={pin.icon} aria-hidden="true"/> : pin.label;
			return onSelect ? <button {...attr} onClick={() => onSelect(pin.id)} aria-pressed={selected === pin.id}>{content}</button>
				: <span {...attr}>{content}</span>;
		})}
		{Number.isFinite(heading) && <div class="vc-heading" aria-hidden="true"
			style={{left:(left + props.camera.x*scale)+'px',top:(top + props.camera.y*scale)+'px',
				transform:'translate(-50%, -50%) rotate('+heading+'deg)'}}>{'>'}</div>}
		{controls && <div class="vc-zoom">
			<button id={id+'-out'} disabled={camera.zoom <= 1 || undefined} aria-label={controls.zoomOutLabel ?? 'Zoom out'} onClick={() => zoom(.5)}>-</button>
			<button id={id+'-in'} disabled={camera.zoom >= 8 || undefined} aria-label={controls.zoomInLabel ?? 'Zoom in'} onClick={() => zoom(2)}>+</button>
		</div>}
	</div>;
}

export function MiniMap(props:MapProps) {
	return <MapSurface props={props}/>;
}
export function TacticalMap(props: MapProps & Controls) {
	return <MapSurface props={props} controls={props}/>;
}
