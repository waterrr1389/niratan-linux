//
//  scrollreader.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

Object.assign(window.hoshiReader, {
    scrollToTarget(target) {
        const rect = this.getRect(target);
        
        if (this.isVertical()) {
            if (rect.left >= 0 && rect.right <= window.innerWidth) {
                return false;
            }
            
            target.scrollIntoView({ block: 'start', inline: 'nearest' });
            return true;
        }
        
        if (rect.top >= 0 && rect.bottom <= window.innerHeight) {
            return false;
        }
        
        target.scrollIntoView({ block: 'start', inline: 'nearest' });
        return true;
    },
    
    calculateProgress() {
        var vertical = this.isVertical();
        var walker = this.createWalker();
        var totalChars = 0;
        var exploredChars = 0;
        var node;
        
        while (node = walker.nextNode()) {
            var nodeLen = this.countChars(node.textContent);
            totalChars += nodeLen;
            
            if (nodeLen > 0) {
                var range = document.createRange();
                range.selectNodeContents(node);
                var rect = range.getBoundingClientRect();
                if (vertical ? (rect.left > window.innerWidth) : (rect.bottom < 0)) {
                    exploredChars += nodeLen;
                }
            }
        }
        
        return totalChars > 0 ? exploredChars / totalChars : 0;
    },
    
    highlightSasayakiCue(cueId, reveal) {
        this.clearSasayakiCue();
        
        const wrappers = this.cueWrappers.get(cueId);
        if (!wrappers?.length) {
            return null;
        }
        
        this.activeCueId = cueId;
        wrappers.forEach(wrapper => wrapper.classList.add('hoshi-sasayaki-active'));
        
        if (reveal && this.scrollToTarget(wrappers[0])) {
            return this.calculateProgress();
        }
        
        return null;
    },
    
    notifyRestoreComplete(fragmentFound = false) {
        this.restoreComplete = true;
        window.webkit?.messageHandlers?.restoreCompleted?.postMessage({
            token: window.hoshiReaderRestoreToken,
            fragmentProgress: fragmentFound ? this.calculateProgress() : 0
        });
    },

    async restoreProgress(progress) {
        await document.fonts.ready;
        if (progress <= 0) {
            this.notifyRestoreComplete();
            return;
        }
        
        var vertical = this.isVertical();
        var walker = this.createWalker();
        var totalChars = 0;
        var node;
        
        while (node = walker.nextNode()) {
            totalChars += this.countChars(node.textContent);
        }
        
        if (totalChars <= 0) {
            this.notifyRestoreComplete();
            return;
        }
        
        // A near-end fraction may round to totalChars, past the final readable glyph.
        var targetCharCount = Math.min(Math.ceil(totalChars * progress), totalChars - 1);
        var runningSum = 0;
        var targetNode = null;
        var targetOffset = 0;
        
        walker = this.createWalker();
        while (node = walker.nextNode()) {
            targetNode = node;
            var nodeLength = this.countChars(node.textContent);
            if (runningSum + nodeLength > targetCharCount) {
                targetOffset = targetCharCount - runningSum;
                break;
            }
            runningSum += nodeLength;
        }
        
        if (targetNode) {
            if (progress >= 0.999999) {
                targetNode.parentElement?.scrollIntoView({ block: 'end', behavior: 'instant' });
                // A large paragraph's end can leave its final readable glyph
                // outside the viewport in vertical writing. Keep the end
                // alignment, then bring that precise glyph into view.
                const range = this.rangeForCharacter(targetNode, targetOffset);
                if (range) {
                    const rect = range.getBoundingClientRect();
                    if (rect.width > 0 && rect.height > 0) {
                        const left = vertical
                            ? (rect.left < 0 ? Math.floor(rect.left) : Math.max(0, Math.ceil(rect.right - window.innerWidth)))
                            : 0;
                        const top = vertical
                            ? 0
                            : (rect.top < 0 ? Math.floor(rect.top) : Math.max(0, Math.ceil(rect.bottom - window.innerHeight)));
                        if (left || top) {
                            window.scrollBy({ left, top, behavior: 'instant' });
                        }
                    }
                }
            } else {
                const range = this.rangeForCharacter(targetNode, targetOffset);
                if (range) {
                    const rect = range.getBoundingClientRect();
                    window.scrollBy({
                        left: vertical ? rect.right - window.innerWidth : 0,
                        top: vertical ? 0 : rect.top,
                        behavior: 'instant'
                    });
                }
            }
        }
        
        requestAnimationFrame(() => {
            requestAnimationFrame(() => this.notifyRestoreComplete());
        });
    },
    
    async jumpToFragment(fragment) {
        await document.fonts.ready;
        var target = fragment && (document.getElementById(fragment) || document.getElementsByName(fragment)[0]);
        
        if (!target || !target.getClientRects().length) {
            this.notifyRestoreComplete();
            return false;
        }
        
        target.scrollIntoView({ behavior: 'instant' });
        requestAnimationFrame(() => {
            requestAnimationFrame(() => this.notifyRestoreComplete(true));
        });
        return true;
    }
});

// Only a scroll after restore can change the bookmark or count as reading.
if (window.webkit?.messageHandlers?.progressChanged) {
    const sendProgress = window.webkit.messageHandlers.progressChanged.postMessage;
    window.webkit.messageHandlers.progressChanged.postMessage = progress => {
        if (window.hoshiReader.restoreComplete) {
            sendProgress({ token: window.hoshiReaderRestoreToken, progress });
        }
    };
}
