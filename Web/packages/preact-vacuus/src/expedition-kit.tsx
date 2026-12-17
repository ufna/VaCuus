// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import {h} from './index.js';
import {FocusGroup} from './focus';

export type CrewMember = {id: string; name: string; role: string; icon?: string};
export function PartyRoster({
	id,
	members,
	leader,
	onLead,
}: {
	id: string;
	members: readonly CrewMember[];
	leader: string;
	onLead: (member: string) => void;
}) {
	return (
		<FocusGroup id={id} ids={members.map((m) => id + '-' + m.id)}>
			{members.map((m) => (
				<button
					id={id + '-' + m.id}
					key={m.id}
					class={'vc-seat' + (m.id === leader ? ' vc-captain' : '')}
					aria-pressed={m.id === leader}
					aria-label={m.name + ', ' + m.role}
					onClick={() => onLead(m.id)}
				>
					{m.icon && <svg src={m.icon} aria-hidden="true" />}
					<div class="vc-seat-name">{m.name}</div>
					<div class="vc-seat-role">{m.role}</div>
				</button>
			))}
		</FocusGroup>
	);
}

export type Resources = Readonly<Record<string, number>>;
export type Exchange = {cost: Resources; grants: Resources};
export type ExchangeResult =
	| {ok: true; balance: Resources}
	| {ok: false; reason: 'invalid' | 'missing' | 'capacity'; item: string};

export function exchange(balance: Resources, offer: Exchange, limits: Resources = {}): ExchangeResult {
	const next: Record<string, number> = Object.create(null);
	const valid = (n: number) => Number.isSafeInteger(n) && n >= 0;
	const owns = (obj: Resources, key: string) => Object.prototype.hasOwnProperty.call(obj, key);
	for (const [item, n] of Object.entries(balance)) {
		if (!item || !valid(n)) return {ok: false, reason: 'invalid', item};
		next[item] = n;
	}
	for (const [item, n] of Object.entries(offer.cost)) {
		if (!item || !valid(n)) return {ok: false, reason: 'invalid', item};
		const rest = (next[item] ?? 0) - n;
		if (rest < 0) return {ok: false, reason: 'missing', item};
		next[item] = rest;
	}
	if (!Object.values(offer.grants).some((n) => n > 0)) return {ok: false, reason: 'invalid', item: ''};
	for (const [item, n] of Object.entries(offer.grants)) {
		const total = (next[item] ?? 0) + n;
		const max = owns(limits, item) ? limits[item] : Number.MAX_SAFE_INTEGER;
		if (!item || !valid(n) || !valid(total) || !valid(max)) return {ok: false, reason: 'invalid', item};
		if (total > max) return {ok: false, reason: 'capacity', item};
		next[item] = total;
	}
	return {ok: true, balance: next};
}

export type TradeOffer = Exchange & {id: string; title: string; icon: string; action: string; detail: string};
export function TradePanel({
	id,
	offers,
	balance,
	limits,
	onTrade,
	format,
}: {
	id: string;
	offers: readonly TradeOffer[];
	balance: Resources;
	limits?: Resources;
	onTrade: (item: TradeOffer, proposal: ExchangeResult) => void;
	format?: (cost: Resources) => string;
}) {
	return (
		<FocusGroup id={id} ids={offers.map((o) => id + '-' + o.id)} columns={Math.max(1, offers.length)}>
			{offers.map((item) => {
				const result = exchange(balance, item, limits);
				const price =
					format?.(item.cost) ??
					Object.entries(item.cost)
						.map(([k, n]) => n + ' ' + k)
						.join(' + ');
				return (
					<button
						id={id + '-' + item.id}
						key={item.id}
						class={'vc-offer' + (result.ok ? '' : ' vc-unavailable')}
						onClick={() => onTrade(item, result)}
					>
						<svg src={item.icon} aria-hidden="true" />
						<div class="vc-offer-title">{item.title}</div>
						<div class="vc-offer-note">{item.detail}</div>
						<div class="vc-offer-price">{price}</div>
						<div class="vc-offer-action">{item.action}</div>
					</button>
				);
			})}
		</FocusGroup>
	);
}

export type QuestObjective = {id: string; title: string; current: number; goal: number; reward: string; claimed: boolean};
export function canClaim(goal: QuestObjective) {
	return (
		!goal.claimed &&
		Number.isFinite(goal.goal) &&
		goal.goal > 0 &&
		Number.isFinite(goal.current) &&
		goal.current >= goal.goal
	);
}
export function QuestBoard({
	id,
	objectives,
	onClaim,
	claim = 'Claim',
	claimed = 'Collected',
}: {
	id: string;
	objectives: readonly QuestObjective[];
	onClaim: (id: string) => void;
	claim?: string;
	claimed?: string;
}) {
	return (
		<FocusGroup id={id} ids={objectives.map((q) => id + '-' + q.id)}>
			{objectives.map((q) => {
				const ready = canClaim(q);
				const progress =
					q.goal > 0 && Number.isFinite(q.current / q.goal) ? Math.max(0, Math.min(1, q.current / q.goal)) : 0;
				return (
					<button
						id={id + '-' + q.id}
						key={q.id}
						class={'vc-objective' + (q.claimed ? ' vc-collected' : ready ? ' vc-ready' : '')}
						onClick={() => {
							if (ready) onClaim(q.id);
						}}
					>
						<div class="vc-goal-title">{q.title}</div>
						<div class="vc-goal-reward">{q.reward}</div>
						<div class="vc-goal-status">
							{q.claimed ? claimed : ready ? claim : q.current + ' / ' + q.goal}
						</div>
						<div class="vc-goal-strip">
							<div style={{width: progress * 100 + '%'}} />
						</div>
					</button>
				);
			})}
		</FocusGroup>
	);
}

export type SaveSlot = {id: string; title: string; summary: string; occupied: boolean; busy?: boolean};
export function SaveSlots({
	id,
	slots,
	onWrite,
	onRead,
	save = 'Save',
	load = 'Load',
	busy = 'Saving...',
}: {
	id: string;
	slots: readonly SaveSlot[];
	onWrite: (id: string) => void;
	onRead: (id: string) => void;
	save?: string;
	load?: string;
	busy?: string;
}) {
	const ids = slots.flatMap((s) => [id + '-' + s.id + '-write', id + '-' + s.id + '-read']);
	return (
		<FocusGroup id={id} ids={ids} columns={2}>
			{slots.map((s, i) => (
				<div class="vc-save" key={s.id}>
					<div class="vc-save-title">{s.title}</div>
					<div class="vc-save-note">{s.summary}</div>
					<button
						id={ids[2 * i]}
						class="vc-write"
						aria-label={s.title + ', ' + save}
						disabled={s.busy || undefined}
						onClick={() => {
							if (!s.busy) onWrite(s.id);
						}}
					>
						{s.busy ? busy : save}
					</button>
					<button
						id={ids[2 * i + 1]}
						class="vc-read"
						aria-label={s.title + ', ' + load}
						disabled={s.busy || !s.occupied || undefined}
						onClick={() => {
							if (!s.busy && s.occupied) onRead(s.id);
						}}
					>
						{load}
					</button>
				</div>
			))}
		</FocusGroup>
	);
}

export type RouteForecast = {icon: string; summary: string; temperature: string; wind: string; visibility: string};
export function RouteConditions({id, forecast}: {id: string; forecast: RouteForecast}) {
	return (
		<div id={id} class="vc-conditions" role="status">
			<svg src={forecast.icon} aria-hidden="true" />
			<div class="vc-weather-name">{forecast.summary}</div>
			<div class="vc-weather-readings">
				{forecast.temperature + '    /    ' + forecast.wind + '    /    ' + forecast.visibility}
			</div>
		</div>
	);
}
