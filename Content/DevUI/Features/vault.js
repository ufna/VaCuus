(function () {
    function get(id) { return document.getElementById(id); }
    function show(id, visible) { get(id).style.setProperty('display', visible ? 'block' : 'none'); }
    function bind(id, run) {
        get(id).addEventListener('click', run);
        get(id).addEventListener('keydown', function (e) {
            if (e.keyIdentifier === 72 || e.keyIdentifier === 1) {
                e.preventDefault();
                run();
            }
        });
    }
    var available = false, effects = false, inspecting = false, spinning = false, backdrop = 0, drag;
    var backgrounds = ['NIGHT', 'DAWN', 'GRID'];
    function labelFX() {
        get('fx').innerRML = available ? 'NIAGARA    /    ' + (effects ? 'ON' : 'OFF') : 'NO NIAGARA';
    }
    vacuus.vaultReady = function (ready) {
        available = effects = ready;
        labelFX();
    };
    function chest(open, hold) {
        inspecting = !!hold;
        get('inspect').innerRML = inspecting ? 'RESUME' : 'INSPECT FX';
        vacuus.emit('vault', inspecting ? { inspect: true } : { open: open });
        get('open').innerRML = open ? 'REPLAY REVEAL' : 'OPEN CHEST';
        show('reward', false);
        show('rarity', false);
        show('story', true);
    }
    vacuus.showRelic = function () {
        show('reward', true);
        show('rarity', true);
        show('story', false);
    };
    function resume() {
        if (!inspecting) return;
        inspecting = false;
        get('inspect').innerRML = 'INSPECT FX';
        vacuus.emit('vault', { inspect: false });
    }
    bind('inspect', function () {
        if (inspecting) return resume();
        spin(false);
        chest(true, true);
    });
    bind('open', function () { chest(true); });
    bind('reset', function () { chest(false); });
    bind('fx', function () {
        if (!available) return;
        resume();
        effects = !effects;
        labelFX();
        vacuus.emit('vault', { fx: effects });
    });
    bind('background', function () {
        backdrop = (backdrop + 1) % backgrounds.length;
        show('dawn', backdrop === 1);
        show('grid', backdrop === 2);
        show('ring', backdrop === 0);
        show('shadow', backdrop !== 2);
        get('help').style.setProperty('color', backdrop === 0 ? '#d5ecff' : '#131a31');
        get('background').innerRML = 'BACKGROUND    /    ' + backgrounds[backdrop];
    });
    function spin(value) {
        resume();
        spinning = value;
        get('spin').innerRML = spinning ? 'PAUSE SPIN' : 'AUTO ROTATE';
        vacuus.emit('inspect', { spin: spinning ? 36 : 0 });
    }
    bind('spin', function () { spin(!spinning); });
    bind('front', function () {
        spin(false);
        vacuus.emit('vault', { front: true });
    });
    get('drag').addEventListener('mousedown', function (e) {
        if (e.button === 0) drag = e.mouseX;
    });
    get('drag').addEventListener('mousemove', function (e) {
        if (drag == null) return;
        resume();
        if (spinning) spin(false);
        vacuus.emit('inspect', { yaw: (e.mouseX - drag) * 0.45 });
        drag = e.mouseX;
    });
    function stop() { drag = null; }
    get('drag').addEventListener('mouseup', stop);
    get('drag').addEventListener('mouseout', stop);
})();
