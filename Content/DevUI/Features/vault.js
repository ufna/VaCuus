(function () {
    function get(id) { return document.getElementById(id); }
    function show(id, visible) { get(id).style.setProperty('display', visible ? 'block' : 'none'); }
    function bind(id, run) {
        var button = get(id), timer;
        // A click can start and finish in the same frame. Hold the feedback
        // long enough to read the new label, including on keyboard activation.
        function activate() {
            if (run() === false) return;
            if (timer != null) clearTimeout(timer);
            button.classList.add('pressed');
            timer = setTimeout(function () {
                button.classList.remove('pressed');
                timer = null;
            }, 680);
        }
        button.addEventListener('click', activate);
        button.addEventListener('keydown', function (e) {
            if (e.keyIdentifier === 72 || e.keyIdentifier === 1) {
                e.preventDefault();
                activate();
            }
        });
    }
    var available = false, effects = false, inspecting = false, spinning = false, backdrop = 0, drag;
    var hidden = false, lens = true, plasma = true, hasLens = false, playing = false, opened = false;
    var hasParticles = false, live = false, fjord = false, night = false, moving = true;
    function updateLens() {
        var material = hasLens && playing && lens && !hidden ? 'material(vault-lens)' : 'none';
        if (live) get('world-lens').style.setProperty('backdrop-filter', material);
        else get('underlay').style.setProperty('filter', material);
    }
    var awards = [['120', 'CRESTS'], ['75', 'ORBS'], ['250', 'CRESTS'], ['30', 'ORBS'], ['180', 'CRESTS'], ['65', 'ORBS']];
    var belt = awards.map(function (item, i) {
        return '<div class="token' + (i % 2 ? '' : ' gold') + '"><svg src="' +
            (i % 2 ? 'orb' : 'crest') + '.svg"/><div class="value">+' + item[0] +
            '</div><div class="label unit">' + item[1] + '</div></div>';
    }).join('');
    get('belt').innerRML = belt + belt;
    function setHidden(value) {
        hidden = value;
        updateLens();
        vacuus.emit('vault', { hide: hidden });
        get('layer').innerRML = hidden ? 'SHOW 3D' : 'HIDE 3D';
        get('preview').style.setProperty('visibility', hidden ? 'hidden' : 'visible');
        show('shadow', !hidden && backdrop !== 2);
        show('help', !hidden);
        show('drag', !hidden);
    }
    bind('layer', function () { setHidden(!hidden); });
    bind('lens', function () {
        lens = !lens;
        updateLens();
        vacuus.emit('vault', { refraction: lens });
        get('lens').innerRML = 'REFRACTION    /    ' + (lens ? 'ON' : 'OFF');
    });
    bind('plasma', function () {
        if (hidden) setHidden(false);
        plasma = !plasma;
        vacuus.emit('vault', { plasma: plasma });
        get('plasma').innerRML = 'PLASMA    /    ' + (plasma ? 'ON' : 'OFF');
        if (plasma && opened && !playing) chest(true, false);
    });
    var backgrounds = ['NIGHT', 'DAWN', 'GRID'];
    function labelFX() {
        get('fx').innerRML = available ? 'NIAGARA    /    ' + (effects ? 'ON' : 'OFF') : 'NO NIAGARA';
    }
    vacuus.vaultReady = function (ready, refracts, overWorld, hasFjord, hasShell) {
        live = !!overWorld;
        fjord = !!hasFjord;
        if (live) {
            get('vault-body').style.setProperty('background-color', '#00000000');
            get('stage').classList.add('live');
            get('chapter').innerRML = fjord ? 'FJORD    /    LIVE WORLD' : 'LIVE WORLD    /    NIAGARA';
            get('story').innerRML = 'The world keeps moving.<br/>Open the chest above it.';
            show('travel', fjord);
            if (fjord) {
                get('stage').classList.add('fjord');
                get('background').innerRML = 'WORLD    /    DAY';
            } else show('background', false);
        }
        hasLens = refracts;
        show('plasma', hasShell);
        show('lens', refracts);
        available = effects = ready;
        labelFX();
    };
    function chest(open, hold) {
        if (hidden) setHidden(false);
        playing = opened = open;
        hasParticles = open && effects;
        updateLens();
        get('track').style.setProperty('top', open ? '157px' : '401px');
        inspecting = !!hold;
        get('inspect').innerRML = inspecting ? 'RESUME' : 'INSPECT FX';
        vacuus.emit('vault', inspecting ? { inspect: true } : { open: open });
        get('open').innerRML = open ? 'REPLAY REVEAL' : 'OPEN CHEST';
        show('reward', false);
        show('rarity', false);
        show('story', true);
    }
    vacuus.vaultSettled = function () {
        playing = hasParticles = false;
        updateLens();
    };
    vacuus.showRelic = function () {
        show('reward', true);
        show('rarity', true);
        show('story', false);
    };
    function resume() {
        if (!inspecting) return;
        inspecting = false;
        if (!effects) hasParticles = false;
        get('inspect').innerRML = 'INSPECT FX';
        vacuus.emit('vault', { inspect: false });
    }
    bind('inspect', function () {
        if (hidden) setHidden(false);
        if (inspecting) return resume();
        spin(false);
        chest(true, true);
    });
    bind('open', function () { chest(true); });
    bind('reset', function () { chest(false); });
    bind('fx', function () {
        if (!available) return false;
        if (hidden) setHidden(false);
        effects = !effects;
        labelFX();
        vacuus.emit('vault', { fx: effects });
        if (!effects && !inspecting) hasParticles = false;
        if (effects && !hasParticles && opened) chest(true, inspecting);
    });
    var lights = ['STUDIO', 'AMBER', 'FROST'], light = 0;
    bind('light', function () {
        if (hidden) setHidden(false);
        light = (light + 1) % lights.length;
        vacuus.emit('vault', { light: light });
        get('light').innerRML = 'LIGHT    /    ' + lights[light];
    });
    bind('travel', function () {
        moving = !moving;
        vacuus.emit('vault', { travel: moving });
        get('travel').innerRML = 'CAMERA    /    ' + (moving ? 'MOVE' : 'STILL');
    });
    bind('background', function () {
        if (fjord) {
            night = !night;
            vacuus.emit('vault', { night: night });
            get('background').innerRML = 'WORLD    /    ' + (night ? 'NIGHT' : 'DAY');
            return;
        }
        backdrop = (backdrop + 1) % backgrounds.length;
        show('dawn', backdrop === 1);
        show('grid', backdrop === 2);
        show('ring', backdrop === 0);
        show('shadow', !hidden && backdrop !== 2);
        get('help').style.setProperty('color', backdrop === 0 ? '#d5ecff' : '#131a31');
        get('background').innerRML = 'BACKGROUND    /    ' + backgrounds[backdrop];
    });
    function spin(value) {
        if (hidden) setHidden(false);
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
