// Resize the design canvas without stretching circular artwork on wide displays.
(function () {
    var lastWidth, lastHeight;
    function fit() {
        var view = vacuus.view;
        if (view.width !== lastWidth || view.height !== lastHeight) {
            var scale = Math.min(view.width / 1600, view.height / 900);
            lastWidth = view.width;
            lastHeight = view.height;
            document.getElementById('stage').style.setProperty('transform',
                'translate(' + ((lastWidth - 1600 * scale) / 2) + 'px, ' +
                ((lastHeight - 900 * scale) / 2) + 'px) scale(' + scale + ')');
        }
        requestAnimationFrame(fit);
    }
    requestAnimationFrame(fit);
})();
