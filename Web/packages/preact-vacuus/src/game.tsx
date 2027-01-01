/// <reference path="./game-dom.d.ts" />
// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h } from './index.js';
import type { ComponentChildren } from 'preact';

type Action = { id: string; label: string; onPress: () => void; disabled?: boolean };

export function ActionButton({ id, label, onPress, disabled }: Action) {
	return <button id={id} class="vc-action" disabled={disabled || undefined}
		aria-label={label} onClick={disabled ? undefined : onPress}>{label}</button>;
}

export function Meter({ id, label, value, max, unit = '' }: {
	id: string; label: string; value: number; max: number; unit?: string;
}) {
	const capacity = Number.isFinite(max) ? Math.max(0, max) : 0;
	const amount = Number.isFinite(value) ? Math.max(0, Math.min(capacity, value)) : 0;
	const caption = amount + ' / ' + capacity + unit;
	return <div class="vc-meter" id={id} role="meter" aria-label={label + ' ' + caption}
		aria-valuemin={0} aria-valuenow={amount} aria-valuemax={capacity}>
		<div class="vc-caption">{label}<span class="vc-value">{caption}</span></div>
		<div class="vc-track"><div class="vc-fill" style={{width: (capacity ? amount * 100 / capacity : 0) + '%'}} /></div>
	</div>;
}

export type Slot = { id: string; label: string; count: number; icon?: string };
export function InventoryGrid({ id, label, items, selected, onSelect }: {
	id: string; label: string; items: readonly Slot[]; selected?: string; onSelect: (id: string) => void;
}) {
	return <div class="vc-grid" role="group" id={id} aria-label={label}>
		{items.map(item => <button key={item.id} id={id + '-' + item.id}
			class={item.id === selected ? 'vc-tile vc-selected' : 'vc-tile'}
			aria-pressed={item.id === selected} aria-label={item.label + ', ' + item.count}
			onClick={() => onSelect(item.id)}>
			{item.icon && <svg class="vc-icon" src={item.icon} aria-hidden="true" />}
			<span class="vc-quantity">{item.count}</span>
			<div class="vc-name">{item.label}</div>
		</button>)}
	</div>;
}

export type Objective = { id: string; label: string; complete: boolean };
export function ObjectiveList({ id, label, items }: { id: string; label: string; items: readonly Objective[] }) {
	return <div id={id} class="vc-objectives">
		<div class="vc-caption">{label}</div>
		{items.map(item => <div key={item.id} class={item.complete ? 'vc-task vc-done' : 'vc-task'}
			role="checkbox" aria-checked={item.complete} aria-readonly="true">
			<span class="vc-check">{item.complete ? '+' : ' '}</span>{item.label}
		</div>)}
	</div>;
}

export function ToastStack({ id, messages, limit = 3 }: {
	id: string; messages: readonly {id: string; text: string}[]; limit?: number;
}) {
	const count = Math.max(0, Math.floor(limit));
	return <div id={id} class="vc-toasts" role="status" aria-live="polite">
		{count > 0 && messages.slice(-count).map(m => <div key={m.id} class="vc-toast">{m.text}</div>)}
	</div>;
}

export function DetailPanel({ id, title, action, children }: {
	id: string; title: string; action: Action; children: ComponentChildren;
}) {
	return <div id={id} class="vc-detail" role="group" aria-label={title}>
		<div class="vc-title">{title}</div>
		<div class="vc-description">{children}</div>
		<ActionButton {...action} />
	</div>;
}

export { Typewriter } from './typewriter';
export type { RevealReason, TypewriterProps } from './typewriter';
export { InputPrompt, useInputDevice } from './input-prompt';
export type { InputDevice, InputPromptProps, PromptBinding } from './input-prompt';

export { PromptButton, RebindButton } from './input-prompt';
export type { RebindRequest } from './input-prompt';
export { WorldMarkers } from './markers';
export type { MarkerFrame, WorldMarker } from './markers';
export { PlayerUI, usePlayerPreferences, defaultPreferences, pseudoLocalize } from './preferences';
export type { PlayerPreferences } from './preferences';
export { PlayerSettings, Toggle, Stepper, TabBar, Leaderboard, Hotbar, SegmentedMeter } from './controls';
export type { Score, HotbarItem, Tab } from './controls';
export { RichText } from './rich-text';
export type { DialogueText, TextRun, RichTextProps } from './rich-text';
export { Dialogue, Subtitles } from './dialogue';
export type { DialogueChoice, DialogueProps, SubtitleCue } from './dialogue';
export { StateMachine, Spring, Timeline } from './motion';
export type { States, SpringProps, TimelineGroup, TimelineProps, TimelineSample, TimelineStep } from './motion';
export { ArcMeter, DialGauge, LineGraph, RadarChart, VectorPath } from './vectors';

export { VirtualList, VirtualGrid, virtualRange } from './virtual';
export type { VirtualGridProps, VirtualListProps, VirtualRange } from './virtual';
export { FocusGroup, ScreenRouter } from './focus';
export type { Direction, FocusLinks, Router, Screen } from './focus';
export { InventorySlots, moveStack } from './slots';
export type { Stack, StackSlot, MoveRequest, MoveFailure, MoveResult } from './slots';
export { SafeArea, defaultTokens, useViewport, safeLayout } from './viewport';
export type { Insets, GameTokens, ViewSize, ViewLayout } from './viewport';
export { SharedElement, ParticleBurst } from './effects';
export type { Bounds } from './effects';
export { MiniMap, TacticalMap, mapProjection } from './map';
export type { MapCamera, MapGeometry, MapPin } from './map';
export { SkillTree, skillState } from './skills';
export type { Skill, SkillState } from './skills';
export { RadialMenu, radialIndex } from './radial';
export type { RadialItem, RadialMenuProps } from './radial';
export { StatComparison } from './comparison';
export type { StatRow, StatComparisonProps } from './comparison';
export { compareItems, placeItem, rotateShape } from './packing';
export type { GridCell, GridRotation, GridItem, GridLayout, GridPlacement, EquipmentSlot, PlacementFailure, PlacementResult } from './packing';
export { GridInventory } from './inventory';
export type { GridInventoryProps } from './inventory';
export { BranchingDialogue } from './branching-dialogue';
export type { BranchingDialogueProps, DialogueNode, DialogueHistoryEntry } from './branching-dialogue';
export { cue, installFeedback } from './feedback';
export { MomentumRail, SceneTransition, railDestination, advanceScene } from './journey';
export type { MomentumRailProps, RailItem, SceneTransitionProps, SceneSample } from './journey';
export { PartyRoster, TradePanel, QuestBoard, SaveSlots, RouteConditions, canClaim, exchange } from './expedition-kit';
export type { CrewMember, Resources, Exchange, ExchangeResult, TradeOffer, QuestObjective, SaveSlot, RouteForecast } from './expedition-kit';

export { bindMaterialParameter } from './model';
export { MotionButton, DepthStack, Layer } from './motion-controls';
export type { MotionButtonProps, DepthStackProps, LayerProps } from './motion-controls';
