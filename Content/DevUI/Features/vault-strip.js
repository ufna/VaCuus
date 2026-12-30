(function () {
    function get(id) { return document.getElementById(id); }
    function populateRibbon() {
        var items = [
            [120, 'CRESTS', 'crest', 'gold'], [75, 'ORBS', 'orb', ''],
            [8, 'SHARDS', 'shard', 'violet'], [30, 'ELIXIRS', 'elixir', 'jade'],
            [250, 'CRESTS', 'crest', 'gold'], [65, 'ORBS', 'orb', '']
        ];
        // Six 200 px slots match one cycle of the conveyor. The second copy covers the seam.
        var row = items.map(function (item) {
            return '<div class="token ' + item[3] + '"><svg src="' + item[2] +
                '.svg"/><div class="value">+' + item[0] +
                '</div><div class="label unit">' + item[1] + '</div></div>';
        }).join('');
        get('belt').innerRML = row + row;
    }
    // Only one view owns the animated SVGs. In card mode this is the filtered underlay.
    if (!get('strip-body')) {
        vacuus.populateRibbon = populateRibbon;
        return;
    }
    populateRibbon();

    var ribbonTimer, lastWidth, lastHeight;
    vacuus.setStrip = function (ribbon) {
        var track = get('track');
        if (ribbonTimer != null) clearTimeout(ribbonTimer);
        if (ribbon) {
            track.classList.remove('leaving');
            track.style.setProperty('display', 'block');
        } else {
            track.classList.add('leaving');
            // Stop the conveyor after its exit so an idle screen can reuse the last UI frame.
            ribbonTimer = setTimeout(function () {
                track.style.setProperty('display', 'none');
                ribbonTimer = null;
            }, 300);
        }
    };
    function fit() {
        var view = vacuus.view;
        if (lastWidth !== view.width || lastHeight !== view.height) {
            lastWidth = view.width;
            lastHeight = view.height;
            get('stage').style.setProperty('transform', 'scale(' + lastWidth / 1000 + ', ' + lastHeight / 140 + ')');
        }
        requestAnimationFrame(fit);
    }
    fit();
})();
