import DOMPurify from 'dompurify/dist/purify.min.js';

Bibi.x({

    id: 'Sanitizer',
    description: 'Content Sanitizer.',
    author: 'Satoru Matsushima (@satorumurmur)',
    version: '1.2.0'

})(function() {

    DOMPurify.addHook('uponSanitizeElement', (node, data) => {
        const tag = (data.tagName || '').toLowerCase();
        if (tag === 'meta') {
            // Allow only safe charset / viewport metadata; block http-equiv refresh/CSP injection
            if (node.hasAttribute && node.hasAttribute('http-equiv')) {
                if (node.parentNode) node.parentNode.removeChild(node);
                return;
            }
            const name = node.getAttribute ? (node.getAttribute('name') || '').toLowerCase() : '';
            const hasCharset = node.hasAttribute && node.hasAttribute('charset');
            if (!hasCharset && name !== 'viewport') {
                if (node.parentNode) node.parentNode.removeChild(node);
            }
        } else if (tag === 'link') {
            const rel = node.getAttribute ? (node.getAttribute('rel') || '').toLowerCase().trim() : '';
            const href = node.getAttribute ? (node.getAttribute('href') || '').trim() : '';
            if (rel !== 'stylesheet' || !href || /^(?:[a-zA-Z][a-zA-Z0-9+.-]*:|\/\/)/.test(href)) {
                if (node.parentNode) node.parentNode.removeChild(node);
            }
        }
    });

    O.sanitizeItemSource = (Source, Opt) => {
        if(Source && typeof Source.Content == 'string' && Opt && typeof Opt.As == 'string') {
            const Settings = O.sanitizeItemSource.Settings[Opt.As];
            if(Settings) {
                (pp => pp ? pp(Source) : true)(Settings.preprocess);
                Source.Content = DOMPurify.sanitize(Source.Content, Settings.Options);
                (pp => pp ? pp(Source) : true)(Settings.postprocess);
                return Source.Content;
            }
        }
        const ErrorMessage = `Sanitizer: Invalid Arguments.`;
        I.note(ErrorMessage, 99999999999, 'ERROR');
        O.error(ErrorMessage);
        throw new Error(ErrorMessage);
    };

        O.sanitizeItemSource.Settings = {
            'HTML': {
                Options: { WHOLE_DOCUMENT: true, ADD_TAGS: ['link', 'meta'], ADD_ATTR: ['xmlns', 'xmlns:epub', 'charset', 'content'] },
                postprocess: (Source) => Source.Content = Source.Content.replace(/(<head[\s>])/, '\n$1').replace(/(<\/body>)/, '$1\n')
            },
            'SVG' : {}
        };

});
