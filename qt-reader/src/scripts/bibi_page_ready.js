// Parameters: %1=isRtl, %2=scrollToEnd, %3=alignImageOnlyInitialRight, %4=alignImageOnlyInitialLeft
(function(){
  var imgs = Array.from(document.querySelectorAll('img, svg image'));
  var ps = imgs.map(function(img){
    return img.decode ? img.decode().catch(function(){}) : Promise.resolve();
  });
  function isIgnorableElement(el) {
    var tag = (el.tagName || '').toUpperCase();
    return tag === 'SCRIPT' || tag === 'STYLE' || tag === 'LINK' ||
           tag === 'META' || tag === 'TITLE';
  }
  function isImageOnlyPage() {
    var body = document.body || document.documentElement;
    var imageLike = document.querySelector('img, svg, object, picture, svg image');
    if (!imageLike || (body.innerText || '').trim().length > 0) return false;
    var meaningful = Array.from(body.children).filter(function(el){
      return !isIgnorableElement(el);
    });
    return meaningful.length > 0 && meaningful.every(function(el){
      var tag = (el.tagName || '').toUpperCase();
      if (tag === 'IMG' || tag === 'SVG' || tag === 'OBJECT' || tag === 'PICTURE') return true;
      return !!(el.querySelector && el.querySelector('img, svg, object, picture, svg image'));
    });
  }
  function isVerticalPage() {
    var html = document.documentElement;
    var body = document.body;
    return (getComputedStyle(html).writingMode || '').indexOf('vertical') === 0 ||
           (body && (getComputedStyle(body).writingMode || '').indexOf('vertical') === 0);
  }
  function usesNegativeScrollLeft(el) {
    if (el.scrollLeft < 0) return true;
    var prev = el.scrollLeft;
    el.scrollLeft = -1;
    var neg = el.scrollLeft < 0;
    el.scrollLeft = prev;
    return neg;
  }
  function scrollToImageOnlyEdge(el, edge) {
    var maxH = Math.max(0, el.scrollWidth - el.clientWidth);
    var neg = usesNegativeScrollLeft(el);
    if (edge === 'left') {
      el.scrollLeft = neg ? -maxH : 0;
    } else {
      el.scrollLeft = neg ? 0 : maxH;
    }
  }
  window._bibiAlignImageOnlyInitialRightEnabled = !!%3;
  window._bibiAlignImageOnlyInitialLeftEnabled = !!%4;
  window._bibiAlignImageOnlyInitialRight = function() {
    var el = document.scrollingElement || document.documentElement;
    if (window._bibiAlignImageOnlyInitialRightEnabled && isImageOnlyPage() && el.scrollWidth > el.clientWidth) {
      scrollToImageOnlyEdge(el, 'right');
      window._bibiAlignImageOnlyInitialRightEnabled = false;
    }
  };
  window._bibiAlignImageOnlyInitialLeft = function() {
    var el = document.scrollingElement || document.documentElement;
    if (window._bibiAlignImageOnlyInitialLeftEnabled && isImageOnlyPage() && el.scrollWidth > el.clientWidth) {
      scrollToImageOnlyEdge(el, 'left');
      window._bibiAlignImageOnlyInitialLeftEnabled = false;
    }
  };
  Promise.all(ps).then(function(){
    requestAnimationFrame(function(){
      var el = document.scrollingElement || document.documentElement;
      var imageOnly = isImageOnlyPage();
      if (%2 && !(imageOnly && (window._bibiAlignImageOnlyInitialRightEnabled || window._bibiAlignImageOnlyInitialLeftEnabled))) {
        var canH = el.scrollWidth > el.clientWidth + 2;
        var canV = el.scrollHeight > el.clientHeight + 2;
        var useHorizontal = (isVerticalPage() && canH) || (!canV && canH);
        if (useHorizontal) {
          var maxH = Math.max(0, el.scrollWidth - el.clientWidth);
          var neg = usesNegativeScrollLeft(el);
          el.scrollLeft = %1 ? (neg ? -maxH : 0) : (neg ? 0 : maxH);
        } else if (canV) {
          el.scrollTop = Math.max(0, el.scrollHeight - el.clientHeight);
        }
      } else if (%3) {
        window._bibiAlignImageOnlyInitialRight();
      } else if (%4) {
        window._bibiAlignImageOnlyInitialLeft();
      }
      if (window._bibiReportReadingPosition) window._bibiReportReadingPosition();
      requestAnimationFrame(function(){
        console.log('%5:epub-page-ready');
      });
    });
  });
})();
