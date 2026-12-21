// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
(function () {
    function byId(id) { return document.getElementById(id); }
    function style(node, name, value) { node.style.setProperty(name, value); }
    function label(id, value) { byId(id).firstChild.data = value; }
    function setClass(node, name, on) {
        if (on) node.classList.add(name);
        else node.classList.remove(name);
    }
    var samples = [
        ['plasma', 'PLASMA CORE', 'Six magnetic filaments spin around a molten core.'],
        ['holo', 'HOLOGRAM', 'A rotating hologram marks a rare inventory item.'],
        ['frost', 'FROSTBITE', 'Ice crystals close in as the freeze front advances.'],
        ['shield', 'SHIELD IMPACT', 'A pulse travels across a curved hexagonal barrier.'],
        ['loot', 'LEGENDARY LOOT', 'A sweep of light reveals the compass in its frame.'],
        ['liquid', 'LIQUID ENERGY', 'Two waves track the charge in a glass power cell.']
    ];
    // These are linear material colours. The last field is the display-space
    // colour of the halo, independent of the renderer's material path.
    var colors = [
        ['ember', 1, .113, .018, '#ff5e24'],
        ['polar', .03, .86, 1, '#31eeff'],
        ['azure', .11, .56, 1, '#5dc5ff'],
        ['ultra', .32, .06, 1, '#9a45ff'],
        ['gold', 1, .54, .02, '#ffc211'],
        ['jade', .025, .94, .42, '#2bffa4']
    ];
    var tint = [0, 1, 2, 3, 4, 5];
    var partner = [3, 5, 4, 0, 2, 1];
    var selected = 0, power = 72, prism = false, auto = true;
    var changing = null, last, elapsed = 0, period = 5000;
    var startPower = power, startMix = 0, mix = 0, highlighted = -1;

    function key() { return 'lab-' + samples[selected][0]; }
    function setTour(on) {
        if (auto === on) return;
        auto = on;
        elapsed = 0;
        startPower = power;
        startMix = mix;
        label('tour', on ? 'STOP TOUR' : 'START TOUR');
        style(byId('timer'), 'width', '0px');
    }
    function applyPower() {
        if (vacuus.setMaterialScalar) vacuus.setMaterialScalar(key(), 'Power', power / 100);
    }
    function updatePower(level, fromSlider) {
        if (!Number.isFinite(level) || power === level) return;
        // Set the value we expect before the widget emits its change event
        // (RmlUi WidgetSlider.cpp:601-611). Only a real edit stops the tour.
        power = level;
        if (fromSlider) setTour(false);
        else byId('power').setAttribute('value', String(power));
        byId('power').setAttribute('aria-valuetext', power + '%');
        label('power-value', power + '%');
        applyPower();
    }
    function halo(id, color) {
        style(byId(id), 'decorator', 'radial-gradient(circle,' + color + '88 0%,' + color + '00 68%)');
    }
    function applyTint(amount) {
        var base = tint[selected], a = colors[base], b = colors[partner[base]];
        if (amount === undefined) {
            halo('bloom', a[4]);
            halo('afterglow', b[4]);
            amount = 0;
        } else if (mix === amount) return;
        mix = amount;
        if (vacuus.setMaterialVector) vacuus.setMaterialVector(key(), 'Tint',
            a[1] + mix * (b[1] - a[1]), a[2] + mix * (b[2] - a[2]), a[3] + mix * (b[3] - a[3]), 1);
        style(byId('bloom'), 'opacity', (1 - mix).toFixed(3));
        style(byId('afterglow'), 'opacity', mix.toFixed(3));
        var index = mix < .5 ? base : partner[base];
        if (highlighted === index) return;
        highlighted = index;
        colors.forEach(function (item, i) {
            var node = byId(item[0]);
            setClass(node, 'chosen', index === i);
            node.setAttribute('aria-pressed', String(index === i));
        });
    }
    function display(index) {
        if (changing) style(changing.node, 'display', 'none');
        var old = byId('plate-' + selected);
        changing = index === selected ? null : {node:old, age:0};
        selected = index;
        var sample = samples[index];
        var plate = byId('plate-' + index);
        style(plate, 'display', 'block');
        style(plate, 'opacity', changing ? '0' : '1');
        style(plate, 'transform', changing ? 'scale(.9)' : 'scale(1)');
        samples.forEach(function (item, i) {
            var tab = byId(item[0]);
            setClass(tab, 'active', index === i);
            tab.setAttribute('aria-pressed', String(index === i));
        });
        label('name', sample[1]);
        style(byId('name'), 'font-size', (sample[1].length > 13 ? 92 : 115) + 'px');
        label('detail', sample[2]);
        label('key', 'shader(' + key() + ')');
        label('sample-index', '0' + (index + 1) + ' / 06');
        applyPower();
        applyTint();
    }
    function choose(index) {
        setTour(false);
        if (index !== selected) display(index);
    }
    // A focusable control gets a Click for Enter and Space directly from
    // ElementDocument.cpp:757-765. Binding those keys too would toggle twice.
    function bind(id, activate) {
        byId(id).addEventListener('click', activate);
    }
    samples.forEach(function (sample, i) {
        bind(sample[0], function () { choose(i); });
    });
    colors.forEach(function (color, i) {
        bind(color[0], function () {
            setTour(false);
            tint[selected] = i;
            applyTint();
        });
    });
    bind('tour', function () { setTour(!auto); });
    bind('prism', function () {
        setTour(false);
        prism = !prism;
        label('prism', 'PRISM FILTER   ' + (prism ? 'ON' : 'OFF'));
        setClass(byId('prism'), 'chosen', prism);
        byId('prism').setAttribute('aria-pressed', String(prism));
        setClass(byId('sample'), 'spectral', prism);
    });
    document.addEventListener('keydown', function (e) {
        if (e.keyIdentifier >= 3 && e.keyIdentifier <= 8) choose(e.keyIdentifier - 3);
    });
    byId('power').addEventListener('mousedown', function () { setTour(false); });
    byId('power').addEventListener('change', function (e) {
        updatePower(Math.max(0, Math.min(100, Math.round(Number(e.params.value)))), true);
    });
    function ease(begin, end) {
        var u = Math.max(0, Math.min(1, (elapsed - begin) / (end - begin)));
        return u * u * (3 - 2 * u);
    }
    function tour(delta) {
        elapsed += delta;
        if (elapsed >= period) {
            startPower = 72;
            startMix = 0;
            updatePower(startPower, false);
            applyTint(0);
            display((selected + Math.floor(elapsed / period)) % samples.length);
            elapsed %= period;
        }
        // Leave the opening and closing poses still for the crossfade.
        var dip = ease(800, 1720), charge = ease(1720, 3180), settle = ease(3500, 4700);
        updatePower(Math.round(startPower + (21 - startPower) * dip + 78 * charge - 27 * settle), false);
        applyTint(startMix + (1 - startMix) * ease(1050, 2400) - ease(3040, 4440));
        style(byId('timer'), 'width', (elapsed / period * 100).toFixed(2) + '%');
    }
    var lastWidth, lastHeight;
    function fit() {
        var view = vacuus.view;
        if (view.width === lastWidth && view.height === lastHeight) return;
        lastWidth = view.width;
        lastHeight = view.height;
        var portrait = lastWidth < lastHeight;
        var w = portrait ? 900 : 1600, h = portrait ? 1600 : 900;
        var scale = Math.min(lastWidth / w, lastHeight / h);
        var stage = byId('stage');
        setClass(stage, 'portrait', portrait);
        style(stage, 'transform', 'translate(' + ((lastWidth - w * scale) / 2) + 'px, ' +
            ((lastHeight - h * scale) / 2) + 'px) scale(' + scale + ')');
    }
    function tick(ms) {
        fit();
        var delta = last === undefined ? 0 : Math.max(0, ms - last);
        last = ms;
        if (auto) tour(delta);
        style(byId('dial'), 'transform', 'rotate(' + ((ms * .006) % 360).toFixed(2) + 'deg)');
        if (selected === 4) {
            style(byId('relic'), 'transform', 'translateY(' + (Math.sin(ms / 520) * 11).toFixed(2) + 'px)');
        }
        if (changing) {
            changing.age += delta;
            var t = Math.min(1, changing.age / 370);
            t = t * t * (3 - 2 * t);
            var active = byId('plate-' + selected);
            style(changing.node, 'opacity', (1 - t).toFixed(3));
            style(changing.node, 'transform', 'scale(' + (1 - t * .08).toFixed(3) + ')');
            style(byId('name'), 'opacity', (.32 + .68 * t).toFixed(3));
            style(byId('name'), 'transform', 'translateX(' + ((1 - t) * 28).toFixed(2) + 'px)');
            style(active, 'opacity', t.toFixed(3));
            style(active, 'transform', 'scale(' + (.9 + t * .1).toFixed(3) + ')');
            if (t >= 1) {
                style(changing.node, 'display', 'none');
                changing = null;
            }
        }
        requestAnimationFrame(tick);
    }
    display(0);
    requestAnimationFrame(tick);
})();
