(function () {
    var power = document.getElementById('power');
    var fill = document.getElementById('charge');
    var cell = document.getElementById('cell');
    var previous;
    function update(ms) {
        var wave = Math.sin(ms / 920);
        var value = Math.round(800 + 84 * wave);
        if (value !== previous) {
            power.firstChild.data = String(value);
            fill.style.setProperty('width', value / 10 + '%');
            previous = value;
        }
        cell.style.setProperty('transform', 'translateY(' + (wave * 14).toFixed(2) + 'px)');
        requestAnimationFrame(update);
    }
    requestAnimationFrame(update);
})();
