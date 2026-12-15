// The scoreboard has a fixed 1080p design grid. Keep the two 24-player
// teams in view in smaller PIE windows, without resizing each row.
(function () {
    var width = 1920, height = 1080;
    function fit() {
        var view = vacuus.view;
        if (width !== view.width || height !== view.height) {
            width = view.width;
            height = view.height;
            var scale = Math.min(width / 1920, height / 1080);
            document.getElementById('stage').style.setProperty('transform',
                'translate(' + ((width - 1920 * scale) / 2) + 'px, ' +
                ((height - 1080 * scale) / 2) + 'px) scale(' + scale + ')');
        }
        requestAnimationFrame(fit);
    }
    requestAnimationFrame(fit);
})();
