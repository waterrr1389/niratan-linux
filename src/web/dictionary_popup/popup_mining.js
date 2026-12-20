//
//  popup_mining.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  Copyright © 2023-2025 Yomitan Authors.
//  Copyright © 2021-2022 Yomichan Authors.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

// https://github.com/yomidevs/yomitan/blob/c0abb9e98a15aeb6b6f8f6e2d91fe5e54240b54a/ext/js/data/anki-note-data-creator.js#L177-L221
function getFrequencyHarmonicRank(frequencies) {
    if (!frequencies || frequencies.length === 0) {
        return DEFAULT_HARMONIC_RANK;
    }

    const values = [];
    const seenDictionaries = new Set();
    frequencies.forEach(freqGroup => {
        const dictionary = freqGroup?.dictionary;
        if (dictionary && seenDictionaries.has(dictionary)) {
            return;
        }
        if (dictionary) {
            seenDictionaries.add(dictionary);
        }

        const firstFreq = freqGroup?.frequencies?.[0];
        if (!firstFreq) {
            return;
        }

        const displayValue = firstFreq.displayValue;
        if (displayValue != null) {
            const match = String(displayValue).match(/^\d+/);
            if (match) {
                const parsed = Number.parseInt(match[0], 10);
                if (parsed > 0) {
                    values.push(parsed);
                    return;
                }
            }
        }

        const val = firstFreq.value;
        if (val && val > 0) {
            values.push(val);
        }
    });

    if (values.length === 0) {
        return DEFAULT_HARMONIC_RANK;
    }

    const sumOfReciprocals = values.reduce((sum, val) => sum + (1 / val), 0);
    return String(Math.floor(values.length / sumOfReciprocals));
}

async function miningContent(expression, reading, frequencies, pitches, rules, matched, entryIndex, popupSelectionText) {
    const idx = entryIndex || 0;
    const furigana = constructFurigana(expression, reading);
    const furiganaPlain = constructFuriganaPlain(expression, reading);
    currentDictionaryMedia = new Map();
    const glossary = constructGlossaryHtml(idx);
    const freqHarmonicRank = getFrequencyHarmonicRank(frequencies);
    const frequenciesHtml = constructFrequencyHtml(frequencies);
    const singleGlossaries = constructSingleGlossaryHtml(idx);
    const dictionaryMedia = currentDictionaryMedia;
    currentDictionaryMedia = null;
    const glossaryFirst = Object.values(singleGlossaries)[0] || '';
    const pitchPositions = constructPitchPositionHtml(pitches);
    const pitchCategories = constructPitchCategories(pitches, reading, rules);
    const phoneticTranscriptions = constructPhoneticTranscriptionsHtml(pitches);

    // A redirect, Back or Forward during the fetch replaces the global maps;
    // the note keeps the mined step's audio and dictionary.
    const urls = audioUrls;
    const selectedDictionary = selectedDictionaries[idx]?.name || '';
    if (!urls[idx] && window.audioSources?.length && window.needsAudio) {
        // A recording chosen in the menu during the fetch is kept.
        const url = await fetchAudioUrl(expression, reading || expression);
        urls[idx] ||= url;
    }

    const audio = urls[idx] || '';

    return {
        expression,
        reading,
        matched,
        furigana,
        furiganaPlain,
        frequenciesHtml,
        freqHarmonicRank,
        glossary,
        glossaryFirst,
        singleGlossaries: JSON.stringify(singleGlossaries),
        pitchPositions,
        pitchCategories,
        phoneticTranscriptions,
        popupSelectionText,
        audio,
        selectedDictionary,
        dictionaryMedia: JSON.stringify([...dictionaryMedia.values()])
    };
}

async function mineEntry(expression, reading, frequencies, pitches, rules, matched, entryIndex, popupSelectionText) {
    // A card host binds the mine to the step shown now, so a selection or
    // Back while the word audio loads does not move it to another step.
    const reservation = webkit.messageHandlers.reserveMine?.postMessage();
    let content;
    try {
        content = await miningContent(
            expression, reading, frequencies, pitches, rules, matched, entryIndex, popupSelectionText
        );
    } catch (error) {
        // mineEntryAtIndex reports the failure through the reservation, so it
        // reaches the step the mine came from.
        if (reservation !== undefined) {
            throw { hoshiReservation: reservation, cause: error };
        }
        throw error;
    }
    return await webkit.messageHandlers.mineEntry.postMessage(content, reservation);
}

