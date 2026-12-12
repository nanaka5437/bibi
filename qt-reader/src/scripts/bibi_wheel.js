// Parameters: %1=SIGN (1=LTR, -1=RTL), %2=console channel token
(function() {
    if (window._bibiWheelInstalled) return;
    window._bibiWheelInstalled = true;
    var SIGN  = %1;
    var _busy = false;
    function isVerticalPage() {
        var html = document.documentElement;
        var body = document.body;
        return (getComputedStyle(html).writingMode || '').indexOf('vertical') === 0 ||
               (body && (getComputedStyle(body).writingMode || '').indexOf('vertical') === 0);
    }
    function isZoomPanPage() {
        return !!document.querySelector('[data-bibi-image-zoom-only="1"]');
    }
    function usesNegativeScrollLeft(el) {
        if (el.scrollLeft < 0) return true;
        var prev = el.scrollLeft;
        el.scrollLeft = -1;
        var neg = el.scrollLeft < 0;
        el.scrollLeft = prev;
        return neg;
    }
    function horizontalEdges(el, maxH) {
        var neg = usesNegativeScrollLeft(el);
        return {
            atLeft:  neg ? (el.scrollLeft <= -maxH + 2) : (el.scrollLeft <= 2),
            atRight: neg ? (el.scrollLeft >= -2)        : (el.scrollLeft >= maxH - 2)
        };
    }
    function emitNav(msg) {
        if (_busy) return;
        _busy = true;
        console.log('%2:' + msg);
        setTimeout(function(){ _busy = false; }, 1000);
    }

    window.addEventListener('wheel', function(e) {
        if (e.ctrlKey) { e.preventDefault(); return; }
        if (e.deltaX === 0 && e.deltaY === 0) return;
        e.preventDefault();
        var el    = document.scrollingElement || document.documentElement;
        var maxH  = Math.max(0, el.scrollWidth  - el.clientWidth);
        var maxV  = Math.max(0, el.scrollHeight - el.clientHeight);
        var canH  = maxH > 2;
        var canV  = maxV > 2;
        var edges = horizontalEdges(el, maxH);
        var atTop = el.scrollTop <= 2;
        var atBottom = el.scrollTop >= maxV - 2;

        if (isZoomPanPage() && (canH || canV)) {
            var dxZ = canH ? (e.deltaX || (!canV ? SIGN * e.deltaY : 0)) : 0;
            var dyZ = canV ? e.deltaY : 0;
            if (dyZ < 0 && atTop) {
                emitNav(SIGN > 0 ? 'epub-nav:left' : 'epub-nav:right');
            } else if (dyZ > 0 && atBottom) {
                emitNav(SIGN > 0 ? 'epub-nav:right' : 'epub-nav:left');
            } else if (dxZ < 0 && edges.atLeft) {
                emitNav('epub-nav:left');
            } else if (dxZ > 0 && edges.atRight) {
                emitNav('epub-nav:right');
            } else {
                el.scrollLeft += dxZ;
                el.scrollTop  += dyZ;
            }
        } else if (canH && canV) {
            if (isVerticalPage()) {
                var dxV = e.deltaY !== 0 ? SIGN * e.deltaY : e.deltaX;
                if (dxV < 0 && edges.atLeft)       emitNav('epub-nav:left');
                else if (dxV > 0 && edges.atRight) emitNav('epub-nav:right');
                else                               window.scrollBy(dxV, 0);
            } else {
                if (e.deltaY < 0 && atTop)         emitNav(SIGN > 0 ? 'epub-nav:left' : 'epub-nav:right');
                else if (e.deltaY > 0 && atBottom) emitNav(SIGN > 0 ? 'epub-nav:right' : 'epub-nav:left');
                else                               window.scrollBy(e.deltaX || 0, e.deltaY);
            }
        } else if (canH) {
            var dx = e.deltaY !== 0 ? SIGN * e.deltaY : e.deltaX;
            if (dx < 0 && edges.atLeft)       emitNav('epub-nav:left');
            else if (dx > 0 && edges.atRight) emitNav('epub-nav:right');
            else                              window.scrollBy(dx, 0);
        } else if (canV) {
            if (e.deltaY < 0 && atTop)         emitNav(SIGN > 0 ? 'epub-nav:left' : 'epub-nav:right');
            else if (e.deltaY > 0 && atBottom) emitNav(SIGN > 0 ? 'epub-nav:right' : 'epub-nav:left');
            else if (e.deltaY !== 0)           window.scrollBy(0, e.deltaY);
            else if (e.deltaX !== 0)           emitNav(e.deltaX > 0 ? 'epub-nav:right' : 'epub-nav:left');
        } else {
            var delta = e.deltaY !== 0 ? SIGN * e.deltaY : e.deltaX;
            if (delta !== 0) emitNav(delta > 0 ? 'epub-nav:right' : 'epub-nav:left');
        }
    }, { passive: false });
})();
