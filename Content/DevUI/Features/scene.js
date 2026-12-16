(function () {
    var drag = document.getElementById('drag');
    var spin = document.getElementById('spin');
    var running = true;
    var start;
    function control(yaw, pitch, rotate) {
        running = rotate;
        spin.innerRML = running ? 'PAUSE ROTATION' : 'AUTO ROTATE';
        vacuus.emit('inspect', { yaw: yaw, pitch: pitch, spin: running ? 24 : 0 });
    }
    function bind(button, action) {
        button.addEventListener('click', action);
        button.addEventListener('keydown', function (e) {
            if (e.keyIdentifier === 72 || e.keyIdentifier === 1) {
                e.preventDefault();
                action();
            }
        });
    }
    bind(document.getElementById('left'), function () { control(-20, 0, false); });
    bind(document.getElementById('right'), function () { control(20, 0, false); });
    bind(spin, function () { control(0, 0, !running); });
    drag.addEventListener('mousedown', function (e) {
        if (e.button === 0) start = [e.mouseX, e.mouseY];
    });
    drag.addEventListener('mousemove', function (e) {
        if (!start) return;
        control((e.mouseX - start[0]) * 0.45, (start[1] - e.mouseY) * 0.45, false);
        start = [e.mouseX, e.mouseY];
    });
    function stop() { start = null; }
    drag.addEventListener('mouseup', stop);
    drag.addEventListener('mouseout', stop);
})();
