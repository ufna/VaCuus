// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { strict as assert } from 'node:assert';
import { test } from 'node:test';
import { readFileSync, existsSync } from 'node:fs';
import { runInNewContext } from 'node:vm';
import { actions, compare, forecast, outfits, routes, snapshot } from './src/field.ts';

const folder = new URL('../../../Content/DevUI/Basecamp/', import.meta.url);
const bundle = readFileSync(new URL('camp.js', folder), 'utf8');

test('every jacket, pose and radial action resolves relative to camp.rml', () => {
    const assets = actions.map(item=>item.icon);
    for(const [index,suit] of outfits.entries()) {
        assets.push(suit.id+'.svg',snapshot(index,-42),snapshot(index,0),snapshot(index,42));
    }
    for(const path of assets) assert.ok(existsSync(new URL(path,folder)),path);
    assert.deepEqual([0,1,2].map(n=>snapshot(n,0)),['character/scout-0.png','character/scout-1.png','character/scout-2.png']);
});

test('each destination offers another route and recommends the same suit in both views', () => {
    for(const [index,site] of routes.entries()) {
        const {nodes,alternative} = forecast(index);
        assert.notEqual(alternative,index);
        assert.equal(nodes.bypass.choices[0].label,'Track '+routes[alternative].label);
        assert.ok(nodes.forecast.text.some(run=>run.text===outfits[site.suit].name));
        for(const [suit,record] of outfits.entries()) {
            const rows = compare(suit,site.suit);
            assert.deepEqual(rows.map(row=>row.base),outfits[site.suit].stats);
            assert.deepEqual(rows.map(row=>row.value),record.stats);
        }
    }
});

// Run the shipped bundle so the native callback, image binding and cue contract
// are covered even where the standalone renderer cannot supply an Unreal scene.
class Element {
    constructor(localName, data) {
        this.localName = localName;
        this.nodeType = localName ? 1 : 3;
        this.data = data;
        this.childNodes = [];
        this.attributes = {};
        this.events = {};
        this.style = {setProperty(name,value) {this[name]=value;}};
    }
    get id() {return this.attributes.id;}
    set id(id) {this.attributes.id=id;}
    get firstChild() {return this.childNodes[0] ?? null;}
    get nextSibling() {
        const list = this.parentNode?.childNodes ?? [];
        return list[list.indexOf(this)+1] ?? null;
    }
    find(id) {
        if(this.id===id) return this;
        for(const child of this.childNodes) {
            const match = child.find(id);
            if(match) return match;
        }
    }
    getAttribute(name) {return this.attributes[name] ?? null;}
    setAttribute(name,value) {this.attributes[name]=String(value);}
    removeAttribute(name) {delete this.attributes[name];}
    addEventListener(name,fn) {this.events[name]=fn;}
    removeEventListener(name) {delete this.events[name];}
    insertBefore(node, anchor) {
        node.remove();
        node.parentNode = this;
        this.childNodes.splice(anchor ? this.childNodes.indexOf(anchor) : this.childNodes.length,0,node);
    }
    remove() {
        const list = this.parentNode?.childNodes;
        if(list) list.splice(list.indexOf(this),1);
        this.parentNode = null;
    }
    querySelectorAll() {return [];}
    focus() {return true;}
}

function simulation() {
    const root = new Element('div');
    root.id = 'mount';
    const frames = new Map(), events = [];
    let token = 0;
    const host = {
        view:{width:1600,height:900},
        emit(name,fields) {events.push({event:name,...fields});return true;},
    };
    runInNewContext(bundle,{
        vacuus:host, Intl:undefined,
        document:{
            createElement:tag=>new Element(tag), createElementNS:(_,tag)=>new Element(tag),
            createTextNode:text=>new Element(null,text), getElementById:id=>root.find(id) ?? null,
            addEventListener(){}, removeEventListener(){},
        },
        requestAnimationFrame(fn) {frames.set(++token,fn); return token;},
        cancelAnimationFrame(id) {frames.delete(id);},
    });
    return {
        events, host, get:id=>root.find(id),
        async click(id) {
            const target = root.find(id);
            assert.ok(target,id);
            target.events.click.call(target,{type:'click',target});
            await Promise.resolve();
        },
        async frame(now) {
            const pending = Array.from(frames.values());
            frames.clear();
            pending.forEach(fn=>fn(now));
            await Promise.resolve();
        },
        close() {
            host.onUnload();
            assert.equal(host.basecampReady,undefined);
            assert.equal(frames.size,0);
            assert.equal(root.childNodes.length,0);
        },
    };
}

test('scene attachment restores the current suit, then the live camera accepts opposite yaw and zoom', async () => {
    const sim = simulation();
    assert.equal(sim.get('scout').getAttribute('vacuus-measure'),'73');
    await sim.click('afterglow');
    assert.equal(sim.get('scout').getAttribute('src'),'character/scout-2.png');
    sim.host.basecampReady();
    await sim.frame(0);
    assert.equal(sim.get('scout').getAttribute('src'),'unreal://vacuus-scout');
    assert.ok(sim.events.some(event=>event.event==='outfit' && event.index===2));
    await sim.click('icebreaker');
    assert.deepEqual(sim.events.at(-1),{event:'outfit',index:1});
    await sim.click('zoom-scout');
    await sim.click('right');
    assert.deepEqual(sim.events.at(-1),{event:'inspect',yaw:-42,pitch:0,spin:0,zoom:1.6,panY:32,panX:0});
    await sim.click('reset');
    assert.equal(sim.events.at(-1).yaw,42);
    sim.close();
});

test('an interrupted chest can open later, a long frame grants exactly one reward cue, a replay grants none', async () => {
    const sim = simulation();
    await sim.click('cache');
    await sim.click('unseal');
    await sim.frame(0);
    await sim.frame(100);
    assert.equal(sim.events.length,0);
    sim.close();

    const game = simulation();
    await game.click('cache');
    await game.click('leave');
    assert.equal(game.events.length,0);
    await game.click('cache');
    await game.click('unseal');
    await game.frame(0);
    await game.frame(900);
    assert.deepEqual(game.events,[{event:'cue',name:'reward'}]);
    assert.ok(game.get('amount'));
    await game.click('unseal');
    await game.click('cache');
    await game.frame(1200);
    assert.ok(game.get('amount'));
    assert.equal(game.events.length,1);
    game.close();
});
