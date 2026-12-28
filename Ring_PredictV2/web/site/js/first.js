// Runs before the page is first painted, and in words that old browsers know too: which page is asked for, is there a game to
// go on with, is this a phone with a camera or a computer that can capture its screen, and can this browser run the rest? (WebAssembly with exceptions and SIMD, and drawing away from the page. main.js notices the rest.)
(function () {
    var root = document.documentElement, saved = null, fits = false, media = navigator.mediaDevices, rules = document.featurePolicy;
    try { saved = JSON.parse(localStorage.getItem('ring-predictor.rings')); } catch (e) { /* nothing kept */ }
    root.setAttribute('data-page', (/^#(maps|location|options)\b/.exec(location.hash) || ['', 'home'])[1]);
    root.setAttribute('data-mode', saved && saved.rings && Object.keys(saved.rings).length ? 'play' : 'start');
    root.setAttribute('data-with', media && media.getDisplayMedia && !matchMedia('(pointer: coarse)').matches && (!rules || rules.allowsFeature('display-capture')) ? 'screen' : 'camera');
    try {
        var tries = [0, 97, 115, 109, 1, 0, 0, 0, 1, 4, 1, 96, 0, 0, 3, 2, 1, 0, 10, 8, 1, 6, 0, 6, 64, 25, 11, 11];
        var simd = [0, 97, 115, 109, 1, 0, 0, 0, 1, 5, 1, 96, 0, 1, 123, 3, 2, 1, 0, 10, 10, 1, 8, 0, 65, 0, 253, 15, 253, 98, 11];
        fits = WebAssembly.validate(new Uint8Array(tries)) && WebAssembly.validate(new Uint8Array(simd))
            && Boolean(new OffscreenCanvas(1, 1).getContext('2d')) && 'at' in Array.prototype && 'noModule' in HTMLScriptElement.prototype;
    } catch (e) { /* what is missing here is missing later on too */ }
    if (!fits) root.setAttribute('data-mode', 'old');
})();
