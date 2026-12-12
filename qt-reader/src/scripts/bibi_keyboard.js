// Parameter: %1=isRtl (0 or 1)
(function() {
    if (window._bibiKeyInstalled) return;
    window._bibiKeyInstalled = true;
    var isRtl = !!%1;
    var SIGN  = isRtl ? -1 : 1;
    var _busy = false;

    function navLeft() {
        _busy = true; console.log('%2:' + 'epub-nav:left');
        setTimeout(function(){ _busy = false; }, 1000);
    }
    function navRight() {
        _busy = true; console.log('%2:' + 'epub-nav:right');
        setTimeout(function(){ _busy = false; }, 1000);
    }
    function navUp() {
        _busy = true; console.log('%2:' + (SIGN > 0 ? 'epub-nav:left' : 'epub-nav:right'));
        setTimeout(function(){ _busy = false; }, 1000);
    }
    function navDown() {
        _busy = true; console.log('%2:' + (SIGN > 0 ? 'epub-nav:right' : 'epub-nav:left'));
        setTimeout(function(){ _busy = false; }, 1000);
    }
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

    window.addEventListener('keydown', function(e) {
        var left  = e.key === 'ArrowLeft';
        var right = e.key === 'ArrowRight';
        var up    = e.key === 'ArrowUp';
        var down  = e.key === 'ArrowDown';
        var pageUp = e.key === 'PageUp';
        var pageDown = e.key === 'PageDown';
        var space = e.key === ' ';
        if (!left && !right && !up && !down && !pageUp && !pageDown && !space) return;
        e.preventDefault();
        e.stopPropagation();
        if (_busy) return;

        var STEP  = Math.max(1, Math.round(window.innerWidth  * 0.5));
        var VSTEP = Math.max(1, Math.round(window.innerHeight * 0.5));
        var el   = document.scrollingElement || document.documentElement;
        var maxH = Math.max(0, el.scrollWidth  - el.clientWidth);
        var maxV = Math.max(0, el.scrollHeight - el.clientHeight);
        var canH = maxH > 2;
        var canV = maxV > 2;
        var backward = up || pageUp || (space && e.shiftKey);
        var forward  = down || pageDown || (space && !e.shiftKey);

        if ((canH || canV) && isZoomPanPage()) {
            var edges = horizontalEdges(el, maxH);
            var atTop = el.scrollTop <= 2;
            var atBot = el.scrollTop >= maxV - 2;
            if (left) {
                if (edges.atLeft) navLeft(); else el.scrollLeft -= STEP;
            } else if (right) {
                if (edges.atRight) navRight(); else el.scrollLeft += STEP;
            } else if (backward) {
                if (atTop) navUp(); else el.scrollTop -= VSTEP;
            } else if (forward) {
                if (atBot) navDown(); else el.scrollTop += VSTEP;
            }
            if (window._bibiReportReadingPosition) window._bibiReportReadingPosition();
            return;
        }

        if (!isVerticalPage()) {
            var st = el.scrollTop;
            var atTop = st <= 2;
            var atBot = st >= maxV - 2;
            if (left) {
                navLeft();
            } else if (right) {
                navRight();
            } else if (canV && backward) {
                if (atTop) navUp();
                else window.scrollBy(0, -VSTEP);
            } else if (canV && forward) {
                if (atBot) navDown();
                else window.scrollBy(0, VSTEP);
            } else if (backward) {
                navUp();
            } else if (forward) {
                navDown();
            }
            if (window._bibiReportReadingPosition) window._bibiReportReadingPosition();
            return;
        }

        if (canH) {
            var edgesH = horizontalEdges(el, maxH);
            var goLeft  = left  || (SIGN < 0 ? forward  : backward);
            var goRight = right || (SIGN < 0 ? backward : forward);
            if (goLeft) {
                if (edgesH.atLeft) navLeft();
                else window.scrollBy(-STEP, 0);
            } else if (goRight) {
                if (edgesH.atRight) navRight();
                else window.scrollBy(STEP, 0);
            }
        } else if (canV) {
            var stV   = el.scrollTop;
            var atTopV = stV <= 2;
            var atBotV = stV >= maxV - 2;
            var goBackV = backward || (SIGN < 0 ? right : left);
            if (goBackV) { if (atTopV) navUp();   else window.scrollBy(0, -VSTEP); }
            else         { if (atBotV) navDown(); else window.scrollBy(0,  VSTEP); }
        } else {
            if (left)          navLeft();
            else if (right)    navRight();
            else if (backward) navUp();
            else               navDown();
        }
        if (window._bibiReportReadingPosition) window._bibiReportReadingPosition();
    }, true);
})();
