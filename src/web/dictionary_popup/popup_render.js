//
//  popup_render.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  Copyright © 2023-2025 Yomitan Authors.
//  Copyright © 2021-2022 Yomichan Authors.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

window.renderPopup = function() {
    const container = document.getElementById('entries-container');
    const querySource = document.getElementById('dictionary-query-source');
    if (querySource && typeof window.dictionaryQuerySource === 'string'
        && querySource.textContent !== window.dictionaryQuerySource) {
        querySource.textContent = window.dictionaryQuerySource;
    }

    const renderGeneration = (window.hoshiPopupRenderGeneration || 0) + 1;
    window.hoshiPopupRenderGeneration = renderGeneration;
    const isCurrentRender = () => renderGeneration === window.hoshiPopupRenderGeneration;
    if (!window.entryCount) {
        return;
    }

    (async () => {
        for (let idx = 0; idx < window.entryCount; idx++) {
            if (!isCurrentRender()) {
                return;
            }
            if (!window.lookupEntries) {
                window.lookupEntries = [];
            }
            if (!window.lookupEntries[idx]) {
                const entries = await webkit.messageHandlers.getEntries.postMessage({
                    start: idx,
                    count: Math.min(4, window.entryCount - idx)
                });
                if (!isCurrentRender()) {
                    return;
                }
                entries.forEach((entry, offset) => {
                    window.lookupEntries[idx + offset] = entry;
                });
            }
            const entry = window.lookupEntries[idx];
            if (!entry) {
                continue;
            }

            if (idx > 0) {
                container.appendChild(document.createElement('hr'));
            }

            const entryDiv = el('div', { className: 'entry' });
            entryDiv.dataset.hoshiEntryIndex = String(idx);
            entryDiv.appendChild(createEntryHeader(entry, idx));

            if (window.audioEnableAutoplay && window.audioSources?.length && idx === 0) {
                // Back or Forward within the delay shows another step, which
                // this entry's autoplay must not play.
                const urls = audioUrls;
                setTimeout(() => {
                    if (urls === audioUrls) {
                        playEntryAudio(idx);
                    }
                }, 70);
            }

            const tags = createTags(entry);
            if (tags) {
                entryDiv.appendChild(tags);
            }

            container.appendChild(entryDiv);
            normalizeDictionaryEntries();
            if (idx === 0 && !container.querySelector('.entry-current')) {
                window.hoshiResetDictionaryEntryFocus();
            }

            const grouped = {};
            entry.glossaries.forEach(g => {
                if (!grouped[g.dictionary]) {
                    grouped[g.dictionary] = [];
                }
                grouped[g.dictionary].push({
                    content: g.content,
                    definitionTags: g.definitionTags,
                    termTags: g.termTags
                });
            });

            const glossarySections = el('div', { className: 'glossary-sections' });
            entryDiv.appendChild(glossarySections);

            const dictNames = Object.keys(grouped);
            glossarySections.classList.toggle('single-section', dictNames.length === 1);
            for (let dictIdx = 0; dictIdx < dictNames.length; dictIdx++) {
                glossarySections.appendChild(
                    createGlossarySection(dictNames[dictIdx], grouped[dictNames[dictIdx]], dictIdx === 0, idx)
                );
                if (idx === 0) {
                    scheduleMasonry();
                    await new Promise(r => requestAnimationFrame(r));
                    if (!isCurrentRender()) {
                        return;
                    }
                }
            }
            observeMasonry(glossarySections);
            applyCustomCSS();

            if (idx === 0 || (idx + 1) % 4 === 0) {
                await new Promise(r => requestAnimationFrame(r));
                if (!isCurrentRender()) {
                    return;
                }
            }
        }

        if (!isCurrentRender()) {
            return;
        }
        container.querySelectorAll('.glossary-content ruby').forEach(ruby => {
            ruby.childNodes.forEach(node => {
                if (node.nodeType === Node.TEXT_NODE && node.textContent.trim()) {
                    const span = document.createElement('span');
                    span.textContent = node.textContent;
                    node.replaceWith(span);
                }
            });
        });

        applyCustomCSS();
    })();

    if (window.twoColumnLayout && !document.getElementById('popup-two-column-layout')) {
        applyTwoColumnLayout(true);
    }

    if (window.compactGlossaries && !document.getElementById('popup-compact-glossaries')) {
        const glossaryStyle = document.createElement('style');
        glossaryStyle.id = 'popup-compact-glossaries';
        glossaryStyle.textContent = `
            ul[data-sc-content="glossary"],
            ol[data-sc-content="glossary"],
            .glossary-list {
                list-style: none;
                padding-left: 0;
                margin: 0;
            }
            ul[data-sc-content="glossary"] > li,
            ol[data-sc-content="glossary"] > li,
            .glossary-list > li {
                display: inline;
            }
            ul[data-sc-content="glossary"] > li:not(:last-child)::after,
            ol[data-sc-content="glossary"] > li:not(:last-child)::after,
            .glossary-list > li:not(:last-child)::after {
                content: " | ";
                opacity: 0.6;
            }
        `;
        document.body.appendChild(glossaryStyle);
    }

    if (window.compactPitchAccents && !document.getElementById('popup-compact-pitch-accents')) {
        const pitchStyle = document.createElement('style');
        pitchStyle.id = 'popup-compact-pitch-accents';
        pitchStyle.textContent = `
            .pitch-entries, .pitch-entries > li { display: inline; }
            .pitch-entries > li { white-space: nowrap; }
            .pitch-entries > li:not(:last-child)::after { content: " | "; opacity: 0.6; white-space: normal; }
            .pitch-dict-label { margin-right: 4px; }
        `;
        document.body.appendChild(pitchStyle);
    }

    applyCustomCSS();

    function isPopupInteractiveTarget(target) {
        return target instanceof Element
            && target.closest('a, button, summary, input, select, textarea, [role="button"], [contenteditable="true"]');
    }

    function isPopupLookupTarget(target) {
        return !!target?.closest('.glossary-content, .expr-tag, .dictionary-query-source');
    }

    function handlePopupLookupAtPoint(target, x, y) {
        if (!isPopupLookupTarget(target)) {
            window.webkit?.messageHandlers?.tapOutside?.postMessage(null);
            return false;
        }
        const querySource = target?.closest('.dictionary-query-source');
        const selected = querySource
            ? window.hoshiSelection?.selectTextAtPoint(
                x,
                y,
                window.scanLength || 16,
                false,
                async payload => {
                    const generation = (window.hoshiDictionaryQueryGeneration || 0) + 1;
                    window.hoshiDictionaryQueryGeneration = generation;
                    const result = await webkit.messageHandlers.queryTextSelected.postMessage(payload);
                    if (generation !== window.hoshiDictionaryQueryGeneration || !result?.entryCount) {
                        return;
                    }
                    redirectDictionaryQuery(result.entryCount);
                    window.hoshiSelection.highlightSelection(result.matchedCharacterCount);
                }
            )
            : window.hoshiSelection?.selectText(x, y, window.scanLength || 16);
        if (!selected) {
            window.webkit?.messageHandlers?.tapOutside?.postMessage(null);
            return false;
        }
        return true;
    }

    if (container.popupInteractionAttached) {
        return;
    }
    container.popupInteractionAttached = true;

    let popupPointerInteraction = null;
    let suppressNextPopupClick = false;
    container.addEventListener('pointerdown', (e) => {
        const target = popupEventTarget(e);
        if (!isPopupLookupTarget(target) || isPopupInteractiveTarget(target)) {
            popupPointerInteraction = null;
            suppressNextPopupClick = false;
            return;
        }
        popupPointerInteraction = {
            x: e.clientX,
            y: e.clientY,
            target,
            didDrag: false
        };
        suppressNextPopupClick = false;
        container.setPointerCapture?.(e.pointerId);
    }, true);

    container.addEventListener('pointermove', (e) => {
        if (!popupPointerInteraction) {
            return;
        }
        const dx = e.clientX - popupPointerInteraction.x;
        const dy = e.clientY - popupPointerInteraction.y;
        if (Math.hypot(dx, dy) > 3) {
            popupPointerInteraction.didDrag = true;
        }
    }, true);

    const releasePopupPointer = (e) => {
        if (container.hasPointerCapture?.(e.pointerId)) {
            container.releasePointerCapture(e.pointerId);
        }
    };

    container.addEventListener('pointerup', (e) => {
        releasePopupPointer(e);
        const interaction = popupPointerInteraction;
        popupPointerInteraction = null;
        if (!interaction) {
            return;
        }
        if (interaction.didDrag || hasPopupSelection()) {
            suppressNextPopupClick = true;
            cachePopupSelection();
            return;
        }
        suppressNextPopupClick = true;
        handlePopupLookupAtPoint(interaction.target, interaction.x, interaction.y);
    }, true);

    container.addEventListener('pointercancel', (e) => {
        releasePopupPointer(e);
        popupPointerInteraction = null;
        suppressNextPopupClick = false;
    }, true);

    container.addEventListener('click', (e) => {
        const target = popupEventTarget(e);
        if (isPopupInteractiveTarget(target)) {
            return;
        }
        if (suppressNextPopupClick) {
            suppressNextPopupClick = false;
            return;
        }
        if (hasPopupSelection()) {
            cachePopupSelection();
            return;
        }
        const kanjiTarget = window.kanjiLookupEnabled ? target?.closest('.kanji-char') : null;
        if (kanjiTarget) {
            lookupKanji(kanjiTarget.textContent);
            return;
        }
        handlePopupLookupAtPoint(target, e.clientX, e.clientY);
    });
};
