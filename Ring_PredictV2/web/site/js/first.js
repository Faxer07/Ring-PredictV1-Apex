// Runs before the page is first painted, and in words that old browsers know too: which page is asked for, is there a game to
// go on with, where does a picture come from (the camera of a phone, the screen of a computer, or a file where the browser
// does not let the page see the screen), and can this browser run the rest? That is WebAssembly with exceptions and SIMD,
// drawing away from the page, and the parts of CSS the layout is made with: Safari 16.4, Chrome 111, Firefox 114.
(function () {
    // GitHub Pages can hand out the page over http too, where the browser gives it no live camera and keeps nothing for later.
    // Only there: the address in the home network is http and has no https to go to.
    if (location.protocol === 'http:' && /\.github\.io$/.test(location.hostname)) return location.replace('https:' + location.href.slice(5));
    var root = document.documentElement, saved = null, fits = false, media = navigator.mediaDevices, rules = document.featurePolicy;
    var seesScreen = media && media.getDisplayMedia && (rules ? rules.allowsFeature('display-capture') : top === self);
    try { saved = JSON.parse(localStorage.getItem('ring-predictor.rings')); } catch (e) { /* nothing kept */ }
    root.setAttribute('data-page', (/^#(maps|location|options)\b/.exec(location.hash) || ['', 'home'])[1]);
    root.setAttribute('data-mode', saved && saved.rings && Object.keys(saved.rings).length ? 'play' : 'start');
    root.setAttribute('data-with', matchMedia('(pointer: coarse)').matches ? 'camera' : seesScreen ? 'screen' : 'file');
    try {
        var tries = [0, 97, 115, 109, 1, 0, 0, 0, 1, 4, 1, 96, 0, 0, 3, 2, 1, 0, 10, 8, 1, 6, 0, 6, 64, 25, 11, 11];
        var simd = [0, 97, 115, 109, 1, 0, 0, 0, 1, 5, 1, 96, 0, 1, 123, 3, 2, 1, 0, 10, 10, 1, 8, 0, 65, 0, 253, 15, 253, 98, 11];
        fits = WebAssembly.validate(new Uint8Array(tries)) && WebAssembly.validate(new Uint8Array(simd))
            && Boolean(new OffscreenCanvas(1, 1).getContext('2d')) && 'roundRect' in CanvasRenderingContext2D.prototype
            && CSS.supports('height', '1svh') && CSS.supports('color', 'color-mix(in srgb, red, red)');
    } catch (e) { /* what is missing here is missing later on too */ }
    if (!fits) root.setAttribute('data-mode', 'old');
})();
