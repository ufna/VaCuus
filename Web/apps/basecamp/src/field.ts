// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import type { DialogueNode, RadialItem, StatRow } from '@vacuus/preact/game';

export const outfits = [
    {id:'sunburst', name:'Sunburst', type:'Alpine shell', stats:[81,74,55]},
    {id:'icebreaker', name:'Icebreaker', type:'Polar down', stats:[93,56,70]},
    {id:'afterglow', name:'Afterglow', type:'Trail runner', stats:[62,96,39]},
];

export function compare(selection:number, equipped:number): StatRow[] {
    return ['Warmth','Agility','Capacity'].map((label, i) => ({
        id:label.toLowerCase(), label, value:outfits[selection].stats[i], base:outfits[equipped].stats[i], max:100,
    }));
}

export const routes = [
    {id:'pass', label:'Glass Pass', x:395,y:339, km:'1.6', altitude:'2,270', time:'1 h 20', difficulty:'Moderate',
        suit:0, brief:'Follow the amber flags across the wind-polished saddle.'},
    {id:'lake', label:'Blue Lake', x:757,y:382, km:'3.8', altitude:'2,680', time:'2 h 15', difficulty:'Easy',
        suit:2, brief:'Skate the frozen shoreline before the last light fades.'},
    {id:'peak', label:'North Peak', x:1062,y:156, km:'6.4', altitude:'3,840', time:'4 h 50', difficulty:'Expert',
        suit:1, brief:'Take the ice stairs to the beacon above the clouds.'},
];

export const chart = {image:'../SummitOps/topo.svg',worldWidth:1280,worldHeight:720};
export const overview = {x:640,y:360,zoom:1};
export const actions:RadialItem[] = [
    {id:'trail',label:'Trail map',icon:'../FieldKit/compass.svg'},
    {id:'radio',label:'Radio',icon:'../FieldKit/radio.svg'},
    {id:'cache',label:'Supply drop',icon:'shard.svg'},
    {id:'outfit',label:'Next suit',icon:'sunburst.svg'},
];

export const confirmKey = {key:'Gamepad_FaceButton_Bottom',icon:'confirm.svg'};
export const reward = 150;
export const balance = (claimed:boolean) => 1250 + (claimed ? reward : 0);

export function forecast(route:number) {
    const alternative = routes[route].id === 'lake' ? 0 : 1;
    const speaker = 'JUNO';
    const nodes:Record<string,DialogueNode> = {
        request:{
            speaker, text:['Scout, do you copy? The lift is out\nabove ', {text:'Glass Pass',tone:'accent'},
                '. Want a new route\nor a weather check?'],
            choices:[
                {id:'shortcut',label:'Show me another route.',next:'bypass'},
                {id:'weather',label:'How cold is it up there?',next:'forecast'},
            ],
        },
        bypass:{
            speaker, text:['I found a sheltered path to\n',{text:routes[alternative].label,tone:'accent'},
                '. I can mark it on your map.'],
            choices:[{id:'track',label:'Track '+routes[alternative].label}],
        },
        forecast:{
            speaker, text:['Cold tonight on the trail to\n',{text:routes[route].label,tone:'accent'},
                '. Pack the ',{text:outfits[routes[route].suit].name,tone:'warning'},' suit.\nSee you up there!'],
            choices:[{id:'copy',label:'Copy that.'}],
        },
    };
    return {nodes, alternative};
}

// A rightward gesture takes the scout from -12 to -54 degrees (VaCuusBasecamp.cpp:205).
// VaCuusScenePreviewComponent.cpp:246-255 applies the yaw as a delta.
export function camera(delta:number, push:number) {
    return {yaw:-delta,pitch:0,spin:0,zoom:1+.6*push,panX:0,panY:32*push};
}

export function previewPose(angle:number) {
    return angle < -21 ? 'left' : angle > 21 ? 'right' : 'front';
}

export function snapshot(suit:number, angle:number) {
    const view = previewPose(angle);
    return 'character/scout-'+suit+(view==='front'?'':'-'+view)+'.png';
}
