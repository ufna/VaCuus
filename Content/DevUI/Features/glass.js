(function () {
    var record = document.getElementById('record');
    var toggle = document.getElementById('switch');
    var elapsed = document.getElementById('elapsed');
    var bands = [];
    for (var i = 0; i < 45; i++) bands.push(document.getElementById('band' + i));
    var paused = false, previous, time = 132, lastSecond;
    function pause() {
        paused = !paused;
        ['left', 'right', 'play'].forEach(function (name) {
            var visible = (name === 'play') === paused;
            document.getElementById(name).style.setProperty('display', visible ? 'block' : 'none');
        });
    }
    toggle.addEventListener('click', pause);
    toggle.addEventListener('keydown', function (e) {
        if (e.keyIdentifier === 72 || e.keyIdentifier === 1) {
            e.preventDefault();
            pause();
        }
    });
    function tick(ms) {
        var dt = previous === undefined ? 0 : (ms - previous) / 1000;
        previous = ms;
        if (!paused) {
            time = (time + dt) % 224;
            record.style.setProperty('transform', 'rotate(' + (time * 36).toFixed(2) + 'deg)');
            var second = Math.floor(time);
            if (second !== lastSecond) {
                lastSecond = second;
                elapsed.firstChild.data = '0' + Math.floor(second / 60) + ':' + ('0' + second % 60).slice(-2);
                bands.forEach(function (band, i) {
                    band.style.setProperty('background-color', i < time * 45 / 224 ? '#ffe98c' : '#dbe4ff7c');
                });
            }
            bands.forEach(function (band, i) {
                var height = 0.18 + 0.82 * Math.abs(Math.sin(i * 0.32 + time * 3) * Math.sin(i * 4.12 - time));
                band.style.setProperty('transform', 'scaleY(' + height.toFixed(3) + ')');
            });
        }
        requestAnimationFrame(tick);
    }
    requestAnimationFrame(tick);
})();
