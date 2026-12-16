//
//  popup_history.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  Copyright © 2023-2025 Yomitan Authors.
//  Copyright © 2021-2022 Yomichan Authors.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

const backStack = [];
const forwardStack = [];
let currentDictionaryEntryIndex = 0;

function getEntriesContainer() {
    return document.getElementById('entries-container');
}

function normalizeDictionaryEntries() {
    const container = getEntriesContainer();
    if (!container) {
        return [];
    }

    const entries = Array.from(container.querySelectorAll('.entry')).filter((entry) => {
        return entry instanceof HTMLElement && entry.offsetParent !== null;
    });
    entries.forEach((entry, index) => {
        entry.dataset.hoshiEntryIndex = String(index);
    });
    currentDictionaryEntryIndex = clamp(currentDictionaryEntryIndex, 0, Math.max(0, entries.length - 1));
    return entries;
}

function getDictionaryEntries() {
    return normalizeDictionaryEntries();
}

function clamp(value, min, max) {
    return Math.max(min, Math.min(max, value));
}

window.hoshiFocusDictionaryEntry = function(index, smooth = true) {
    const entries = getDictionaryEntries();
    if (!entries.length) {
        return false;
    }

    index = clamp(Number(index) || 0, 0, entries.length - 1);
    entries.forEach((entry) => entry.classList.remove('entry-current'));

    const entry = entries[index];
    entry.classList.add('entry-current');
    currentDictionaryEntryIndex = index;
    entry.scrollIntoView({
        block: 'start',
        inline: 'nearest',
        behavior: smooth ? 'smooth' : 'auto'
    });
    return true;
};

window.hoshiMoveDictionaryEntry = function(direction, count = 1) {
    direction = Number(direction);
    count = Number(count);
    if (!Number.isFinite(direction) || direction === 0) {
        return false;
    }
    if (!Number.isFinite(count)) {
        count = 1;
    }

    count = Math.max(1, Math.floor(count));
    const sign = direction > 0 ? 1 : -1;
    return window.hoshiFocusDictionaryEntry(currentDictionaryEntryIndex + sign * count, true);
};

window.hoshiResetDictionaryEntryFocus = function() {
    currentDictionaryEntryIndex = 0;
    return window.hoshiFocusDictionaryEntry(0, false);
};

function redirect(count) {
    backStack.push(snapshot());
    forwardStack.length = 0;
    window.lookupEntries = undefined;
    window.entryCount = count;
    currentDictionaryEntryIndex = 0;
    audioUrls = {};
    audioLists = {};
    selectedDictionaries = {};
    document.getElementById('entries-container').innerHTML = '';
    syncButtonFrames();
    window.renderPopup();
    requestAnimationFrame(() => {
        document.scrollingElement.scrollTop = 0;
        requestAnimationFrame(() => {
            document.scrollingElement.scrollTop = 0;
        });
    });
}

function redirectDictionaryQuery(count) {
    const container = document.getElementById('entries-container');
    const querySource = document.getElementById('dictionary-query-source');
    const queryDivider = container.querySelector('.dictionary-query-source-divider');
    if (!querySource || !queryDivider) {
        redirect(count);
        return;
    }

    backStack.push(snapshot());
    forwardStack.length = 0;
    window.lookupEntries = undefined;
    window.entryCount = count;
    currentDictionaryEntryIndex = 0;
    audioUrls = {};
    audioLists = {};
    selectedDictionaries = {};
    container.replaceChildren(querySource, queryDivider);
    syncButtonFrames();
    window.renderPopup();
    requestAnimationFrame(() => {
        document.scrollingElement.scrollTop = 0;
        requestAnimationFrame(() => {
            document.scrollingElement.scrollTop = 0;
        });
    });
}

function buildKanjiEntry(data) {
    const entry = el('div', { className: 'entry kanji-entry' });

    const header = el('div', { className: 'entry-header' });
    header.appendChild(el('span', { className: 'kanji', textContent: data.character }));
    entry.appendChild(header);

    const sections = el('div', { className: 'glossary-sections single-section' });
    data.entries.forEach(e => {
        const details = el('details', { className: 'glossary-group', open: true });

        const summary = el('summary', { className: 'dict-label' });
        summary.appendChild(el('span', { className: 'dict-name', textContent: e.dictName }));
        details.appendChild(summary);

        const dictWrapper = el('div', { 'data-dictionary': e.dictName });
        const tagsRow = createGlossaryTags([
            ...(e.tags || []),
            ...(e.stats || []).map(stat => `${stat.label} ${stat.value}`)
        ]);
        if (tagsRow) {
            dictWrapper.appendChild(tagsRow);
        }

        const content = el('div', { className: 'glossary-content' });
        if (e.onyomi) {
            content.appendChild(el('div', { className: 'kanji-reading' }, [
                el('span', { className: 'kanji-reading-label', textContent: '音' }),
                document.createTextNode(e.onyomi)
            ]));
        }
        if (e.kunyomi) {
            content.appendChild(el('div', { className: 'kanji-reading' }, [
                el('span', { className: 'kanji-reading-label', textContent: '訓' }),
                document.createTextNode(e.kunyomi)
            ]));
        }
        if (e.meanings.length) {
            if (e.onyomi || e.kunyomi) {
                content.appendChild(el('hr', { className: 'kanji-separator' }));
            }
            content.appendChild(el('ul', {}, e.meanings.map(m => el('li', { textContent: m }))));
        }
        dictWrapper.appendChild(content);
        details.appendChild(dictWrapper);
        sections.appendChild(details);
    });
    entry.appendChild(sections);

    return entry;
}

function redirectKanji(data) {
    backStack.push(snapshot());
    forwardStack.length = 0;
    window.lookupEntries = undefined;
    window.entryCount = 0;
    currentDictionaryEntryIndex = 0;
    audioUrls = {};
    selectedDictionaries = {};
    const container = document.getElementById('entries-container');
    container.replaceChildren(buildKanjiEntry(data));
    normalizeDictionaryEntries();
    syncButtonFrames();
    requestAnimationFrame(() => {
        document.scrollingElement.scrollTop = 0;
        requestAnimationFrame(() => {
            document.scrollingElement.scrollTop = 0;
        });
    });
}

async function lookupKanji(kanji) {
    const data = await webkit.messageHandlers.kanjiRedirect.postMessage(kanji);
    if (data) {
        redirectKanji(data);
    }
}

// A history step keeps its word-audio and dictionary choices, so Back and
// Forward show and mine them again; Swift's popup.js clears them on restore.
// This departs from Swift for the owner decision that a selection inside the
// card is a step of the same card.
function snapshot() {
    const container = document.getElementById('entries-container');
    return {
        nodes: [...container.childNodes],
        scrollTop: document.scrollingElement.scrollTop,
        lookupEntries: window.lookupEntries,
        entryCount: window.entryCount,
        currentDictionaryEntryIndex,
        audioUrls,
        audioLists,
        selectedDictionaries,
    };
}

function restore(s) {
    const container = document.getElementById('entries-container');
    container.replaceChildren(...s.nodes);
    window.lookupEntries = s.lookupEntries;
    window.entryCount = s.entryCount;
    currentDictionaryEntryIndex = s.currentDictionaryEntryIndex || 0;
    audioUrls = s.audioUrls;
    audioLists = s.audioLists;
    selectedDictionaries = s.selectedDictionaries;
    normalizeDictionaryEntries();
    window.hoshiFocusDictionaryEntry(currentDictionaryEntryIndex, false);
    requestAnimationFrame(syncButtonFrames);
    scheduleMasonry();
    requestAnimationFrame(() => {
        document.scrollingElement.scrollTop = s.scrollTop;
    });
}

function navigate(org, to) {
    if (!org.length) {
        return;
    }
    to.push(snapshot());
    restore(org.pop());
}
window.navigateBack = () => navigate(backStack, forwardStack);
window.navigateForward = () => navigate(forwardStack, backStack);

