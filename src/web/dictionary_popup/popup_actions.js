//
//  popup_actions.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  Copyright © 2023-2025 Yomitan Authors.
//  Copyright © 2021-2022 Yomichan Authors.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

async function fetchAudioSources(template, expression, reading) {
    const url = template
    .replace('{term}', encodeURIComponent(expression))
    .replace('{reading}', encodeURIComponent(reading));
    try {
        const response = await fetch(`audio://?url=${encodeURIComponent(url)}`);
        // The host answers an unreachable source with an error whose body
        // never ends, so reading it would hold up the card for good.
        if (!response.ok) {
            return [];
        }
        const data = await response.json();
        if (data.type !== 'audioSourceList') {
            return [];
        }
        return (data.audioSources || []).filter(source => {
            try {
                const url = new URL(source?.url);
                return (url.protocol === 'http:' || url.protocol === 'https:') &&
                    !url.username && !url.password;
            } catch {
                return false;
            }
        });
    } catch {
        return [];
    }
}

// A recording's kind is its name up to the first ':', trimmed ("OALD10 US"
// for "OALD10 US: /skwɪʃ/"); a name without ':' is the kind whole. A
// recording without a name has no kind.
function recordingKind(name) {
    const kind = typeof name === 'string' ? name.split(':', 1)[0].trim() : '';
    return kind || null;
}

// The default recording is the first one of the first source, in list order,
// that has any. When the profile prefers a kind of recording
// (window.preferredRecording, {source, kind}; an empty kind is the source's
// first recording) and its source lists one, that one wins even over an
// earlier source; no source after the preferred one is fetched once a
// recording was found.
async function fetchAudioUrl(expression, reading) {
    const templates = window.audioSources;
    if (!templates?.length) return null;

    const preferred = window.preferredRecording;
    const preferredIndex = preferred ? templates.indexOf(preferred.source) : -1;
    let first = null;
    for (const [index, template] of templates.entries()) {
        if (first !== null && index > preferredIndex) break;
        if (first !== null && index < preferredIndex) continue;
        const entries = await fetchAudioSources(template, expression, reading);
        if (index === preferredIndex) {
            const match = preferred.kind
                ? entries.find(entry => recordingKind(entry.name) === preferred.kind)
                : entries[0];
            if (match) return match.url;
        }
        first ??= entries[0]?.url ?? null;
    }
    return first;
}

// A recording chosen in the audio menu becomes the profile's preferred kind,
// for this document at once and for later ones through the host. A recording
// without a kind is remembered as its source's first recording.
function rememberRecording(recording) {
    if (!recording?.source) return;
    window.preferredRecording = { source: recording.source, kind: recording.kind || '' };
    window.webkit?.messageHandlers?.rememberRecording?.postMessage(window.preferredRecording);
}

async function fetchAudioList(entryIndex) {
    // The list belongs to the step that asked, even if another shows by the
    // time it loads.
    const lists = audioLists;
    if (lists[entryIndex]) {
        return lists[entryIndex];
    }
    const entry = window.lookupEntries?.[entryIndex];
    const templates = window.audioSources;
    if (!entry || !templates?.length) {
        return [];
    }

    const list = [];
    for (const [index, template] of templates.entries()) {
        const entries = await fetchAudioSources(template, entry.expression, entry.reading || entry.expression);
        const sourceName = window.audioSourceNames?.[index] || 'Audio';
        entries.forEach(item => list.push({
            name: item.name ? `${sourceName}: ${item.name}` : sourceName,
            url: item.url,
            source: template,
            kind: recordingKind(item.name)
        }));
    }
    lists[entryIndex] = list;
    return list;
}

async function getAudioMenu(entryIndex) {
    // The selection is the asking step's, even if another shows by the time
    // the list loads.
    const urls = audioUrls;
    const list = await fetchAudioList(entryIndex);
    const counts = {};
    return {
        names: list.map(item => {
            counts[item.name] = (counts[item.name] || 0) + 1;
            return counts[item.name] > 1 ? `${item.name} ${counts[item.name]}` : item.name;
        }),
        selected: list.findIndex(item => item.url === urls[entryIndex])
    };
}

async function showAudioSourceMenu(entryIndex, x, y) {
    const handler = window.webkit?.messageHandlers?.audioSourceMenu;
    if (!handler) { return; }
    const urls = audioUrls;
    const menu = await getAudioMenu(entryIndex);
    // A menu for a step no longer shown would list another word's sources.
    if (urls !== audioUrls) { return; }
    handler.postMessage({ entryIndex, names: menu.names, selected: menu.selected, x, y });
}

function playWordAudio(audioUrl) {
    const playHandler = window.webkit?.messageHandlers?.playWordAudio;
    if (!playHandler) {
        return false;
    }

    try {
        playHandler.postMessage({
            url: audioUrl,
            mode: window.audioPlaybackMode || 'interrupt'
        });
        return true;
    } catch {
        return false;
    }
}

function syncButtonFrames() {
    const buttonFrames = window.webkit?.messageHandlers?.buttonFrames;
    if (!buttonFrames) {
        return;
    }
    if (window.hoshiUseInlineActionButtons) {
        buttonFrames.postMessage([]);
        return;
    }

    const frames = [...document.querySelectorAll('.button-slot')].map(slot => {
        const rect = slot.getBoundingClientRect();
        const useViewportCoordinates = Boolean(window.hoshiUseViewportButtonFrames);
        return {
            kind: slot.dataset.kind,
            entryIndex: Number(slot.dataset.entryIndex),
            x: rect.left + (useViewportCoordinates ? 0 : window.scrollX),
            y: rect.top + (useViewportCoordinates ? 0 : window.scrollY),
            width: rect.width,
            height: rect.height,
            state: slot.dataset.state || 'default',
            enabled: slot.dataset.enabled !== 'false'
        };
    });
    buttonFrames.postMessage(frames);
}

window.addEventListener('scroll', () => requestAnimationFrame(syncButtonFrames), { passive: true });

function createButtonSlot(kind, entryIndex, enabled = true) {
    const isInline = Boolean(window.hoshiUseInlineActionButtons);
    const slot = el(isInline ? 'button' : 'span', {
        className: `button-slot${isInline ? ' inline-action-button' : ''}`,
        'data-kind': kind,
        'data-entry-index': entryIndex,
        'data-enabled': String(enabled)
    });
    updateButtonSlot(slot, { state: 'default', enabled });

    if (isInline) {
        slot.type = 'button';
        slot.onclick = async event => {
            event.preventDefault();
            event.stopPropagation();
            if (slot.dataset.enabled === 'false') { return; }
            if (kind === 'audio') {
                await playEntryAudio(entryIndex);
            } else if (kind === 'context') {
                await prepareContextMiningAtIndex(entryIndex);
            } else if (kind === 'viewNote') {
                await openAnkiNoteAtIndex(entryIndex);
            } else {
                await mineEntryAtIndex(entryIndex);
            }
        };
        if (kind === 'audio') {
            slot.addEventListener('contextmenu', event => {
                event.preventDefault();
                event.stopPropagation();
                if (slot.dataset.enabled === 'false') { return; }
                showAudioSourceMenu(entryIndex, event.clientX, event.clientY);
            });
        }
    }

    return slot;
}

function getButtonSlot(kind, entryIndex) {
    return document.querySelector(`.button-slot[data-kind="${kind}"][data-entry-index="${entryIndex}"]`);
}

function updateButtonSlot(slot, changes) {
    if (!slot) { return; }
    if ('state' in changes) { slot.dataset.state = changes.state; }
    if ('enabled' in changes) { slot.dataset.enabled = String(changes.enabled); }
    if ('noteIDs' in changes) { slot.dataset.noteIds = changes.noteIDs.map(String).join(' '); }
    if ('hidden' in changes) { slot.hidden = Boolean(changes.hidden); }

    if (slot.classList.contains('inline-action-button')) {
        const kind = slot.dataset.kind;
        const state = slot.dataset.state || 'default';
        const enabled = slot.dataset.enabled !== 'false';
        slot.disabled = !enabled;
        const title = inlineButtonTitle(kind, state);
        slot.setAttribute('aria-label', title);
        slot.title = title;
        slot.innerHTML = inlineButtonIcon(kind, state);
    }

    if (slot.isConnected) {
        requestAnimationFrame(syncButtonFrames);
    }
}

function inlineButtonTitle(kind, state) {
    if (kind === 'audio') {
        return window.hoshiLabels?.playAudio || 'Play Audio';
    }
    if (kind === 'context') {
        return window.contextMiningLabel || 'Select Context';
    }
    if (kind === 'viewNote') {
        return window.viewAnkiNoteLabel || 'View added note in Anki';
    }
    if (state === 'duplicate') {
        return window.allowDupes ? 'Already in Anki, add again' : 'Already in Anki';
    }
    return window.hoshiLabels?.addToAnki || 'Add to Anki';
}

function inlineButtonIcon(kind, state) {
    if (kind === 'audio') {
        if (state === 'error') {
            return '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 9h4l5-4v14l-5-4H4z"/><path d="M17 9l4 6m0-6l-4 6" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>';
        }
        return '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 9h4l5-4v14l-5-4H4z"/><path d="M16 9c1 1 1.5 2 1.5 3s-.5 2-1.5 3m3-9c2 2 3 4 3 6s-1 4-3 6" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>';
    }
    if (kind === 'context') {
        return '<svg viewBox="0 0 24 24" aria-hidden="true"><rect x="5" y="5" width="12" height="12" rx="2" fill="none" stroke="currentColor" stroke-width="2"/><path d="M8 9h6M8 13h4M9 19h10V9" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>';
    }
    if (kind === 'viewNote') {
        const systemSymbol = window.hoshiInlineButtonSymbols?.viewNote;
        if (systemSymbol) {
            return `<span class="inline-system-symbol" style="--inline-system-symbol-mask: url(${systemSymbol})" aria-hidden="true"></span>`;
        }
        return '<svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="10.5" cy="10.5" r="5.5" fill="none" stroke="currentColor" stroke-width="2"/><path d="M15 15l5 5" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>';
    }
    if (state === 'duplicate') {
        const systemSymbol = window.hoshiInlineButtonSymbols?.duplicate;
        if (systemSymbol) {
            return `<span class="inline-system-symbol" style="--inline-system-symbol-mask: url(${systemSymbol})" aria-hidden="true"></span>`;
        }
        return '<svg viewBox="0 0 24 24" aria-hidden="true"><rect x="5" y="7" width="11" height="11" rx="2" fill="none" stroke="currentColor" stroke-width="2"/><rect x="8" y="4" width="11" height="11" rx="2" fill="none" stroke="currentColor" stroke-width="2"/><path d="M10 11h7m-3.5-3.5v7" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>';
    }
    return '<svg viewBox="0 0 24 24" aria-hidden="true"><rect x="5" y="5" width="14" height="14" rx="2" fill="none" stroke="currentColor" stroke-width="2"/><path d="M12 8v8m-4-4h8" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>';
}

async function playEntryAudio(entryIndex, sourceIndex = null) {
    const entry = window.lookupEntries?.[entryIndex];
    if (!entry) { return; }
    const audioSlot = getButtonSlot('audio', entryIndex);

    // The step's own map: a redirect, Back or Forward during the fetch shows
    // another step, whose word a late playback must not interrupt.
    const urls = audioUrls;
    updateButtonSlot(audioSlot, { state: 'loading' });
    if (sourceIndex !== null) {
        const choice = (await fetchAudioList(entryIndex))[sourceIndex];
        urls[entryIndex] = choice?.url || null;
        rememberRecording(choice);
    } else if (!urls[entryIndex]) {
        // A recording chosen in the menu during the fetch is kept.
        const url = await fetchAudioUrl(entry.expression, entry.reading);
        urls[entryIndex] ||= url;
    }
    updateButtonSlot(audioSlot, { state: 'default' });
    if (urls !== audioUrls) { return; }
    if (!urls[entryIndex] || !playWordAudio(urls[entryIndex])) {
        updateButtonSlot(audioSlot, { state: 'error' });
        setTimeout(() => {
            // Another lookup may have started meanwhile.
            if (audioSlot?.dataset.state === 'error') {
                updateButtonSlot(audioSlot, { state: 'default' });
            }
        }, 1500);
    }
}

// The reply marks the buttons of the step the mine started from, even when
// Back or Forward shows another step meanwhile; restoring that step shows
// them, because a selection inside the card is a step of the same card.
async function mineEntryAtIndex(entryIndex) {
    const entry = window.lookupEntries?.[entryIndex];
    if (!entry) { return; }
    const { expression, reading, frequencies, pitches, rules, matched } = entry;
    const mineSlot = getButtonSlot('mine', entryIndex);
    const viewNoteSlot = getButtonSlot('viewNote', entryIndex);

    lastSelection = getPopupSelectionText();
    updateButtonSlot(mineSlot, { enabled: false });
    webkit.messageHandlers.miningFeedback.postMessage({
        status: 'pending',
        message: window.hoshiLabels?.preparingCard || 'Preparing card…'
    });

    let result;
    try {
        result = await mineEntry(
            expression,
            reading,
            frequencies,
            pitches,
            rules,
            matched,
            entryIndex,
            lastSelection
        );
    } catch (failure) {
        const reservation = failure?.hoshiReservation;
        const error = reservation === undefined ? failure : failure.cause;
        const detail = error instanceof Error ? error.message : String(error || window.hoshiLabels?.unknownError || 'Unknown error');
        const feedback = {
            status: 'failed',
            message: (window.hoshiLabels?.prepareCardFailed || 'Unable to prepare the card: %@').replace('%@', detail)
        };
        if (reservation === undefined) {
            webkit.messageHandlers.miningFeedback.postMessage(feedback);
        } else {
            webkit.messageHandlers.reserveMine.cancel(reservation, feedback);
        }
        updateButtonSlot(mineSlot, { state: 'default', enabled: true });
        return;
    }

    if (result?.status === 'added' && result.noteID) {
        showAnkiNoteButton(entryIndex, result.noteID, viewNoteSlot);
    }
    try {
        const duplicateLookup = await webkit.messageHandlers.duplicateCheck.postMessage(expression);
        applyAnkiDuplicateLookup(entryIndex, duplicateLookup, { mine: mineSlot, viewNote: viewNoteSlot });
    } catch {
        const isDuplicate = result?.status === 'added' || result?.status === 'duplicate';
        updateButtonSlot(mineSlot, {
            state: isDuplicate ? 'duplicate' : 'default',
            enabled: !isDuplicate || Boolean(window.allowDupes)
        });
    }
}

async function openAnkiNoteAtIndex(entryIndex) {
    const viewNoteSlot = getButtonSlot('viewNote', entryIndex);
    const noteIDs = viewNoteSlot?.dataset.noteIds?.split(' ').filter(Boolean) || [];
    if (noteIDs.length === 0) { return; }

    updateButtonSlot(viewNoteSlot, { enabled: false });
    try {
        await webkit.messageHandlers.openAnkiNote.postMessage(noteIDs);
    } finally {
        updateButtonSlot(viewNoteSlot, { enabled: true });
    }
}

function normalizedAnkiNoteIDs(noteIDs) {
    if (noteIDs === null || noteIDs === undefined) { return []; }
    if (Array.isArray(noteIDs)) { return noteIDs.filter(Boolean); }
    if (typeof noteIDs === 'object') { return Object.values(noteIDs).filter(Boolean); }
    return [noteIDs].filter(Boolean);
}

function showAnkiNoteButton(entryIndex, noteIDs, slot = null) {
    const viewNoteSlot = slot || getButtonSlot('viewNote', entryIndex);
    const normalizedNoteIDs = normalizedAnkiNoteIDs(noteIDs);
    if (!viewNoteSlot || normalizedNoteIDs.length === 0) { return; }
    updateButtonSlot(viewNoteSlot, {
        noteIDs: normalizedNoteIDs,
        hidden: false,
        enabled: true
    });
}

function applyAnkiDuplicateLookup(entryIndex, duplicateLookup, slots = {}) {
    const isDuplicate = Boolean(duplicateLookup?.isDuplicate);
    const mineSlot = slots.mine || getButtonSlot('mine', entryIndex);
    updateButtonSlot(mineSlot, {
        state: isDuplicate ? 'duplicate' : 'default',
        enabled: !(isDuplicate && !window.allowDupes)
    });

    const noteIDs = normalizedAnkiNoteIDs(duplicateLookup?.noteIDs);
    if (isDuplicate && noteIDs.length > 0) {
        showAnkiNoteButton(entryIndex, noteIDs, slots.viewNote);
    }
}

window.hoshiShowAnkiNoteButton = showAnkiNoteButton;

async function prepareContextMiningAtIndex(entryIndex) {
    const entry = window.lookupEntries?.[entryIndex];
    if (!entry || !window.contextMiningAvailable) { return; }
    const { expression, reading, frequencies, pitches, rules, matched } = entry;
    const popupSelectionText = getPopupSelectionText();
    const content = await miningContent(
        expression, reading, frequencies, pitches, rules, matched, entryIndex, popupSelectionText
    );
    content._entryIndex = String(entryIndex);
    webkit.messageHandlers.prepareContextMining.postMessage(content);
}

