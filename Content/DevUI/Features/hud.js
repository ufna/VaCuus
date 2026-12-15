// Reuse the demo driver's 0–100 sweep for the gauge and the numeric readout.
(function () {
    var telemetry = vacuus.model('hud');
    var speed = document.getElementById('speed');
    var last;
    function frame() {
        var value = telemetry.get('Health');
        if (typeof value === 'number') {
            var next = Math.round(140 + 1.5 * value);
            if (next !== last) {
                speed.firstChild.data = String(next);
                last = next;
            }
        }
        requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
})();
