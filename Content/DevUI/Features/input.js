var relics = ['FROST SHARD', 'SOLAR COMPASS', 'POWER CORE'];
var ranks = ['LEGENDARY', 'RARE', 'EPIC'];
var shown = document.getElementById('relic');
function selectRelic(i) {
    shown.setAttribute('rect', [1024, 0, 512][i] + ' 0 512 512');
    document.getElementById('picked').innerRML = relics[i];
    document.getElementById('rank').innerRML = ranks[i];
}
relics.forEach(function (name, i) {
    var slot = document.getElementById('item' + i);
    slot.addEventListener('click', function () { selectRelic(i); });
    slot.addEventListener('keydown', function (e) {
        if (e.keyIdentifier === 72 || e.keyIdentifier === 1) {
            e.preventDefault();
            selectRelic(i);
        }
    });
});
requestAnimationFrame(function () { document.getElementById('item0').focus(); });
function floatRelic(ms) {
    document.getElementById('display').style.setProperty('transform',
        'translateY(' + (12 * Math.sin(ms / 530)).toFixed(2) + 'px) rotate(' + (3 * Math.sin(ms / 1000)).toFixed(2) + 'deg)');
    requestAnimationFrame(floatRelic);
}
requestAnimationFrame(floatRelic);
