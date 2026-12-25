// SPDX-License-Identifier: GPL-3.0-or-later
//
// Request/reply handlers settle the page's promises; feedback and selection
// are one-way.
// hoshiShowSelectionStep relies on popup_history.js's global redirect.

(() => {
    if (!window.renderPopup || !window.qt?.webChannelTransport) return;

    new QWebChannel(qt.webChannelTransport, channel => {
        const bridge = channel.objects.dictionaryBridge;
        if (!bridge) return;
        window.webkit ??= {};
        const messageHandlers = window.webkit.messageHandlers ??= {};
        const pending = new Map();
        let nextRequest = window.hoshiMiningRequestBase ?? 0;
        // The host gives every document its own base, so it also names this
        // document to the host.
        const documentToken = nextRequest;
        bridge.replyReady?.connect((id, payload) => {
            const resolve = pending.get(id);
            if (resolve) {
                pending.delete(id);
                resolve(payload);
            }
        });

        // A reserved request already holds its id (reserveMine) and names its
        // document, so the host drops it once this document was replaced.
        const request = (method, data, fallback, reserved) => {
            if (!bridge[method] || !bridge.replyReady) return Promise.resolve(fallback);
            return new Promise(resolve => {
                const id = reserved ?? ++nextRequest;
                pending.set(id, resolve);
                if (reserved === undefined) {
                    bridge[method](id, data);
                } else {
                    bridge[method](id, data, documentToken);
                }
            });
        };
        if (bridge.playWordAudio) {
            messageHandlers.playWordAudio = { postMessage: data => bridge.playWordAudio(data.url) };
        }
        if (bridge.showAudioSourceMenu) {
            messageHandlers.audioSourceMenu = { postMessage: data => bridge.showAudioSourceMenu(data) };
        }
        if (bridge.rememberRecording) {
            messageHandlers.rememberRecording = { postMessage: data => bridge.rememberRecording(data) };
        }
        // A card host binds a mine to the step shown when it starts, before
        // its word audio loads; the mine then posts under the same id.
        if (bridge.reserveMine) {
            messageHandlers.reserveMine = {
                postMessage: () => {
                    const id = ++nextRequest;
                    bridge.reserveMine(id, documentToken);
                    return id;
                },
                cancel: (id, feedback) => bridge.cancelMine?.(id, documentToken, feedback ?? null)
            };
        }
        messageHandlers.mineEntry = {
            postMessage: (data, reserved) => request(reserved === undefined ? 'mineEntry' : 'mineReserved', data, {
                status: 'failed', message: 'Unable to add card.'
            }, reserved)
        };
        messageHandlers.duplicateCheck = {
            postMessage: word => request('duplicateCheck', word)
        };
        messageHandlers.openAnkiNote = {
            postMessage: async ids => {
                if (Array.isArray(ids) && ids.every(id => typeof id === 'string')) {
                    document.activeElement?.blur();
                    await new Promise(resolve => setTimeout(resolve, 0));
                    bridge.openAnkiNote?.(ids);
                }
            }
        };
        messageHandlers.miningFeedback = { postMessage: data => bridge.miningFeedback?.(data) };
        messageHandlers.getEntries = {
            postMessage: data => request('getEntries', data, [])
        };
        messageHandlers.lookupRedirect = {
            postMessage: query => request('lookupRedirect', query, 0)
        };
        messageHandlers.queryTextSelected = {
            postMessage: data => request('queryTextSelected', data,
                { entryCount: 0, matchedCharacterCount: 0 })
        };
        messageHandlers.textSelected = { postMessage: data => bridge.textSelected?.(data) };
        // A tap inside the popup that hits no word.
        messageHandlers.tapOutside = { postMessage: () => bridge.popupTapped?.() };
        // A tap on the document outside the entries is no word either; the
        // entries' own taps are decided by popup_render.js.
        document.addEventListener('click', event => {
            if (!document.getElementById('entries-container')?.contains(event.target)) {
                messageHandlers.tapOutside.postMessage(null);
            }
        });
        // A selection inside the card that the host looked up in place: the
        // highlight goes first, so Back restores the earlier step without it,
        // and the entries render as one more history step, as a link redirect
        // does.
        window.hoshiShowSelectionStep = count => {
            window.hoshiSelection?.clearSelection();
            redirect(count);
        };
        if (window.hoshiMiningOptions) Object.assign(window, window.hoshiMiningOptions);
        window.hoshiUseInlineActionButtons = true;
        window.renderPopup();
        // The second frame starts once the first, with the beginning of the
        // first entry, is drawn; the rest follows frame by frame.
        if (bridge.entriesPainted) {
            requestAnimationFrame(() => requestAnimationFrame(
                () => bridge.entriesPainted(documentToken)));
        }
    });
})();
