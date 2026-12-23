//
//  popup_entry.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  Copyright © 2023-2025 Yomitan Authors.
//  Copyright © 2021-2022 Yomichan Authors.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

function createEntryHeader(entry, idx) {
    const { expression, reading } = entry;
    const header = el('div', { className: 'entry-header' });

    const expressionSpan = el('span', { className: 'expression' });
    let needsScroll = false;
    if (reading && reading !== expression) {
        needsScroll = buildFuriganaEl(expressionSpan, expression, reading);
    } else {
        expressionSpan.append(...wrapKanji(expression));
    }
    if (needsScroll) {
        const expressionScroll = el('div', { className: 'expression-scroll' });
        expressionScroll.appendChild(expressionSpan);
        header.appendChild(expressionScroll);
    } else {
        header.appendChild(expressionSpan);
    }

    const buttonsContainer = el('div', { className: 'header-buttons' });

    if (window.audioSources?.length) {
        buttonsContainer.appendChild(createButtonSlot('audio', idx));
    }

    if (window.contextMiningAvailable) {
        buttonsContainer.appendChild(createButtonSlot('context', idx));
    }

    const mineSlot = createButtonSlot('mine', idx, false);
    buttonsContainer.appendChild(mineSlot);
    const viewNoteSlot = createButtonSlot('viewNote', idx, false);
    viewNoteSlot.hidden = true;
    buttonsContainer.appendChild(viewNoteSlot);
    const duplicateCheck = window.webkit?.messageHandlers?.duplicateCheck;
    if (duplicateCheck) {
        Promise.resolve().then(() => duplicateCheck.postMessage(expression)).then(duplicateLookup => {
            applyAnkiDuplicateLookup(idx, duplicateLookup, { mine: mineSlot, viewNote: viewNoteSlot });
        }).catch(() => {});
    }

    header.appendChild(buttonsContainer);

    requestAnimationFrame(syncButtonFrames);

    return header;
}

// Dictionary and custom styles ask for the desktop's appearance; the popup
// answers with its own theme.
function followPopupTheme(css) {
    const dark = document.documentElement.dataset.niratanColorScheme === 'dark';
    return css.replace(/\(\s*prefers-color-scheme\s*:\s*(dark|light)\s*\)/gi, (_, scheme) =>
        (scheme.toLowerCase() === 'dark') === dark ? '(min-width: 0px)' : '(max-width: -1px)');
}

// Keeps the source, so an open document can follow a later theme.
function setThemedCss(style, css) {
    style.themedCss = css;
    style.textContent = followPopupTheme(css);
}

// Called after the document's theme changed, and for nodes kept through a change.
window.hoshiPopupThemeChanged = function(root = document) {
    root.querySelectorAll('style').forEach(style => {
        if (style.themedCss !== undefined) {
            style.textContent = followPopupTheme(style.themedCss);
        }
    });
};

function createGlossarySection(dictName, contents, isFirst, entryIdx) {
    const details = el('details', { className: 'glossary-group' });
    const collapsed = window.collapseMode === 'Collapse All'
    || (window.collapseMode === 'Custom' && window.collapsedDictionaries.includes(dictName));
    details.open = !collapsed || (window.expandFirstDictionary && isFirst);

    const summary = el('summary', { className: 'dict-label' });
    summary.appendChild(el('span', { className: 'dict-name', textContent: dictName }));
    let timer = null, longPressed = false;
    const toggleSelection = () => {
        longPressed = true;
        const selected = selectedDictionaries[entryIdx];
        selected?.label.classList.remove('selected');
        if (selected?.name === dictName) {
            delete selectedDictionaries[entryIdx];
        } else {
            selectedDictionaries[entryIdx] = { name: dictName, label: summary };
            summary.classList.add('selected');
        }
    };
    summary.addEventListener('pointerdown', () => {
        longPressed = false;
        timer = setTimeout(toggleSelection, 400);
    });
    const cancel = () => { clearTimeout(timer); };
    summary.addEventListener('pointerup', cancel);
    summary.addEventListener('pointercancel', cancel);
    summary.addEventListener('click', (e) => { if (longPressed) e.preventDefault(); });
    details.appendChild(summary);

    const dictWrapper = document.createElement('div');
    dictWrapper.setAttribute('data-dictionary', dictName);

    const dictStyle = window.dictionaryStyles?.[dictName] ?? '';
    const style = document.createElement('style');
    setThemedCss(style, `
        :where(div)[data-dictionary="${dictName}"] {
            color: #000;
            :where([data-niratan-color-scheme="dark"]) & { color: #fff; }
            ${dictStyle}
        }
    `.trim());
    dictWrapper.appendChild(style);

    const termTags = [...new Set(parseTags(contents[0]?.termTags))];
    const renderContent = (parent, content) => {
        try {
            renderStructuredContent(parent, JSON.parse(content), null, dictName);
        } catch {
            renderStructuredContent(parent, content, null, dictName);
        }
    };

    const termTagsRow = createGlossaryTags(termTags);
    if (termTagsRow) {
        dictWrapper.appendChild(termTagsRow);
    }

    if (contents.length > 1) {
        const ol = el('ol');
        let prevTags = null;
        contents.forEach((item) => {
            const li = el('li');
            const parsedTags = parseTags(item.definitionTags).filter(tag => !NUMERIC_TAG.test(tag));
            const posTags = [...new Set(parsedTags.filter(isPartOfSpeech))].sort();
            const currentTags = JSON.stringify(posTags);
            const filteredTags = parsedTags.filter(tag => !isPartOfSpeech(tag) || !(prevTags !== null && prevTags === currentTags));
            const tags = createGlossaryTags(filteredTags);
            if (tags) {
                li.appendChild(tags);
            }
            const content = el('div', { className: 'glossary-content' });
            renderContent(content, item.content);
            li.appendChild(content);
            ol.appendChild(li);
            prevTags = currentTags;
        });
        dictWrapper.appendChild(ol);
    } else {
        contents.forEach((item) => {
            const wrapper = el('div');
            const tags = createGlossaryTags(parseTags(item.definitionTags).filter(tag => !NUMERIC_TAG.test(tag)));
            if (tags) {
                wrapper.appendChild(tags);
            }
            const content = el('div', { className: 'glossary-content' });
            renderContent(content, item.content);
            wrapper.appendChild(content);
            dictWrapper.appendChild(wrapper);
        });
    }

    details.appendChild(dictWrapper);
    return details;
}

function applyCustomCSS() {
    const existingStyle = document.getElementById('popup-custom-css');
    existingStyle?.remove();

    if (!window.customCSS) {
        return;
    }

    const customStyle = document.createElement('style');
    customStyle.id = 'popup-custom-css';
    setThemedCss(customStyle, window.customCSS);
    document.body.appendChild(customStyle);
}

