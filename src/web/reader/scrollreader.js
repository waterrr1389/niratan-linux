//
//  scrollreader.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

Object.assign(window.hoshiReader, {
    // How far the chapter is scrolled along its text, and how far it can be.
    scrollRange() {
        const scroller = document.scrollingElement;
        return this.isVertical()
            ? { position: Math.abs(scroller.scrollLeft), end: scroller.scrollWidth - scroller.clientWidth }
            : { position: scroller.scrollTop, end: scroller.scrollHeight - scroller.clientHeight };
    },

    // A fraction of a pixel stays unreachable on scaled screens.
    canScroll(forward) {
        const { position, end } = this.scrollRange();
        return forward ? position < end - 1 : position > 1;
    },

    // Vertical text runs to the left, where scroll positions are negative. At
    // once, whatever the book's stylesheet says, so the place can be read after.
    scrollAlong(position) {
        const behavior = 'instant';
        window.scrollTo(this.isVertical() ? { left: -position, behavior } : { top: position, behavior });
    },

    // Keeps a tenth of the view, so the eye finds the line it was on.
    paginate(direction) {
        const forward = direction === 'forward';
        if (!this.canScroll(forward)) {
            if (forward) {
                // The host moves on or finishes the book, which a report of the
                // scrolling before must not take back.
                clearTimeout(window.hoshiLateProgressPost);
            }
            return 'limit';
        }
        const view = this.isVertical() ? window.innerWidth : window.innerHeight;
        this.scrollAlong(this.scrollRange().position + (forward ? 0.9 : -0.9) * view);
        return this.calculateProgress();
    },

    // The wheel scrolls along the text, which the browser only does for
    // horizontal text. Past an end it turns the chapter when `turnsChapters`,
    // but only as a new movement: the notches or the swipe that reached the end
    // stop there. The browser ties a movement without a pause to the document it
    // began in, so one that turned the chapter is scrolled on here as well.
    registerWheelNavigation(turnsChapters) {
        const movementPause = 250;
        const browserMovementPause = 500;
        let lastWheel = performance.now();
        let carriedOver = true;
        document.addEventListener('wheel', event => {
            if (event.ctrlKey || event.metaKey || event.altKey || event.shiftKey ||
                Math.abs(event.deltaX) > Math.abs(event.deltaY) || event.deltaY === 0) {
                return;
            }
            const forward = event.deltaY > 0;
            const pause = event.timeStamp - lastWheel;
            const fresh = pause > movementPause;
            carriedOver &&= pause <= browserMovementPause;
            lastWheel = event.timeStamp;
            if (!this.canScroll(forward)) {
                if (fresh && turnsChapters && window.getSelection()?.isCollapsed !== false) {
                    this.requestPageTurn(forward);
                }
                return;
            }
            if (!this.isVertical() && !carriedOver) {
                return;
            }
            event.preventDefault();
            this.scrollAlong(this.scrollRange().position + event.deltaY);
        }, { passive: false });
    },

    requestPageTurn(forward) {
        window.webkit?.messageHandlers?.wheelNavigation?.postMessage({
            token: window.hoshiReaderRestoreToken,
            direction: forward ? 'forward' : 'backward'
        });
    },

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
    
    revealSasayakiCue(wrapper) {
        return this.scrollToTarget(wrapper);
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

// The browser would scroll by its own steps for these keys, sideways against
// the direction of vertical text, and not leave the chapter. They turn pages as
// they do while the reader page holds the keyboard.
document.addEventListener('keydown', event => {
    if (event.ctrlKey || event.metaKey || event.altKey || event.shiftKey) {
        return;
    }
    const forward = [' ', 'ArrowRight', 'ArrowDown', 'PageDown'].includes(event.key);
    if (forward || ['ArrowLeft', 'ArrowUp', 'PageUp'].includes(event.key)) {
        event.preventDefault();
        window.hoshiReader.requestPageTurn(forward);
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
