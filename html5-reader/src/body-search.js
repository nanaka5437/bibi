// Search the body without changing the DOM: CFI ranges must refer to the same
// nodes that epub.js will subsequently render.
const excluded = 'script,style,noscript,template,rt,rp,svg,img,object,picture,video,audio,iframe,input,select,textarea,[hidden],[aria-hidden="true"]';
const BLOCK_TAGS = new Set([
  'ADDRESS','ARTICLE','ASIDE','BLOCKQUOTE','BR','DD','DETAILS','DIALOG','DIV',
  'DL','DT','FIELDSET','FIGCAPTION','FIGURE','FOOTER','FORM','H1','H2','H3',
  'H4','H5','H6','HEADER','HGROUP','HR','LI','MAIN','NAV','OL','P','PRE',
  'SECTION','TABLE','TBODY','TD','TFOOT','TH','THEAD','TR','UL',
]);

function isVisibleTextNode(node, body) {
  if (!node.parentElement || node.parentElement.closest(excluded)) return false;
  // display:none hides the whole subtree, but visibility is inherited and
  // a descendant can override it, so only the nearest declaration counts.
  let visibility = '';
  for (let parent = node.parentElement; parent; parent = parent.parentElement) {
    if (parent.style?.display === 'none') return false;
    if (!visibility && parent.style?.visibility && parent.style.visibility !== 'inherit')
      visibility = parent.style.visibility;
    if (parent === body) break;
  }
  return !['hidden', 'collapse'].includes(visibility);
}

function buildSearchableText(body) {
  let text = '';
  const map = []; // { node, start, end } for each char in text
  let lastWasSpace = true;

  function appendSpace(node, offset) {
    if (lastWasSpace) return;
    text += ' ';
    map.push({ node, start: offset, end: offset });
    lastWasSpace = true;
  }

  function walk(el) {
    for (let child = el.firstChild; child; child = child.nextSibling) {
      if (child.nodeType === 3) { // TEXT_NODE
        if (!isVisibleTextNode(child, body)) continue;
        const raw = child.textContent || '';
        for (let i = 0; i < raw.length; i++) {
          const ch = raw[i];
          if (/\s/.test(ch)) {
            if (!lastWasSpace) {
              text += ' ';
              map.push({ node: child, start: i, end: i + 1 });
              lastWasSpace = true;
            }
          } else {
            text += ch;
            map.push({ node: child, start: i, end: i + 1 });
            lastWasSpace = false;
          }
        }
      } else if (child.nodeType === 1) { // ELEMENT_NODE
        if (child.matches?.(excluded) || child.style?.display === 'none') continue;
        const isBlock = BLOCK_TAGS.has((child.tagName || '').toUpperCase());
        if (isBlock && map.length > 0) {
          const prev = map[map.length - 1];
          appendSpace(prev.node, prev.end);
        }
        walk(child);
        if (isBlock && map.length > 0) {
          const prev = map[map.length - 1];
          appendSpace(prev.node, prev.end);
        }
      }
    }
  }

  walk(body);
  // Trim trailing synthetic space
  while (text.length > 0 && text[text.length - 1] === ' ') {
    text = text.slice(0, -1);
    map.pop();
  }
  return { text, map };
}

export function findBodyMatches(section, query, limit = 500) {
  const doc = section.document;
  const body = doc.querySelector('body');
  if (!body || !query || limit <= 0) return [];
  const normalizedQuery = query.trim().replace(/\s+/g, ' ');
  if (!normalizedQuery) return [];

  const { text, map } = buildSearchableText(body);
  if (!text) return [];

  const pattern = new RegExp(normalizedQuery.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), 'gi');
  const matches = [];
  for (let match; matches.length < limit && (match = pattern.exec(text));) {
    const startPos = match.index;
    const endPos = match.index + match[0].length - 1;
    const startMap = map[startPos];
    const endMap = map[endPos];
    if (startMap && endMap) {
      const range = doc.createRange();
      range.setStart(startMap.node, startMap.start);
      range.setEnd(endMap.node, endMap.end);
      const ctxStart = Math.max(0, startPos - 75);
      const ctxEnd = Math.min(text.length, startPos + match[0].length + 75);
      matches.push({
        cfi: section.cfiFromRange(range),
        excerpt: `${ctxStart ? '…' : ''}${text.slice(ctxStart, ctxEnd)}${ctxEnd < text.length ? '…' : ''}`,
      });
    }
    // Keep overlapping literal matches, like the previous epub.js search.
    pattern.lastIndex = match.index + 1;
  }
  return matches;
}
