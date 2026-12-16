//
//  reader.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

Object.assign(window.hoshiReader, {
    horizontalPageColumns: 1,
    horizontalSpreadPageSize: null,
    horizontalTerminalPageTarget: null,
    horizontalContentMetricsCache: null,
    measurePageStarts: false,
    pageStartsMeasured: false,
    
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
                var rect = this.getRect(range);
                if ((vertical ? rect.top : rect.left) < 0) {
                    exploredChars += nodeLen;
                }
            }
        }
        
        return totalChars > 0 ? exploredChars / totalChars : 0;
    },
    
    registerSnapScroll(initialScroll) {
        if (window.snapScrollRegistered) {
            return;
        }
        window.snapScrollRegistered = true;
        window.lastPageScroll = initialScroll;
        
        var context = this.getScrollContext();
        context.scrollEl.addEventListener('scroll', function () {
            if (context.vertical) {
                var currentScroll = context.scrollEl.scrollTop;
                var snappedScroll = Math.round(currentScroll / context.pageSize) * context.pageSize;
                if (Math.abs(currentScroll - snappedScroll) > 1) {
                    context.scrollEl.scrollTop = window.lastPageScroll;
                } else {
                    window.lastPageScroll = snappedScroll;
                }
            } else {
                var currentScroll = context.scrollEl.scrollLeft;
                var snappedScroll = Math.round(currentScroll / context.pageSize) * context.pageSize;
                if (Math.abs(currentScroll - snappedScroll) > 1) {
                    context.scrollEl.scrollLeft = window.lastPageScroll;
                } else {
                    window.lastPageScroll = snappedScroll;
                }
            }
        }, { passive: true });
    },
    
    registerWheelNavigation(enabled) {
        window.hoshiWheelNavigationEnabled = !!enabled;
        if (window.hoshiWheelNavigationRegistered) {
            return;
        }
        window.hoshiWheelNavigationRegistered = true;
        window.hoshiLastWheelNavigationTime = 0;

        const isIgnoredTarget = (target) => {
            const element = target instanceof Element ? target : target?.parentElement;
            if (!element) {
                return false;
            }
            return !!element.closest([
                'input',
                'textarea',
                'select',
                'button',
                '[contenteditable="true"]',
                '[data-hoshi-popup]',
                '.popup',
                '.dictionary-popup',
                '.popover',
                '[role="dialog"]'
            ].join(','));
        };

        document.addEventListener('wheel', function (event) {
            if (!window.hoshiWheelNavigationEnabled) {
                return;
            }
            if (event.ctrlKey || event.metaKey || event.altKey || event.shiftKey) {
                return;
            }
            if (Math.abs(event.deltaX) > Math.abs(event.deltaY) || event.deltaY === 0) {
                return;
            }
            if (isIgnoredTarget(event.target)) {
                return;
            }
            if (window.getSelection && window.getSelection()?.isCollapsed === false) {
                return;
            }

            const now = Date.now();
            if (now - window.hoshiLastWheelNavigationTime < 170) {
                event.preventDefault();
                return;
            }

            const direction = event.deltaY > 0 ? 'forward' : 'backward';
            window.hoshiLastWheelNavigationTime = now;
            event.preventDefault();
            window.webkit?.messageHandlers?.wheelNavigation?.postMessage({
                token: window.hoshiReaderRestoreToken,
                direction
            });
        }, { passive: false });
    },

    notifyRestoreComplete(fragmentFound = false, reportPageProgress = false) {
        window.webkit?.messageHandlers?.restoreCompleted?.postMessage({
            token: window.hoshiReaderRestoreToken,
            fragmentProgress: fragmentFound ? this.calculateProgress() : 0,
            pageProgress: reportPageProgress ? this.calculateProgress() : undefined
        });
        this.registerPageTracking();
    },

    pageCount(context) {
        if (context.pageSize <= 0 || context.maxScroll <= context.limitTolerance) {
            return 1;
        }
        // The last page may be a partial step that stops at maxScroll.
        return Math.ceil((context.maxScroll - context.limitTolerance) / context.pageSize) + 1;
    },

    currentPageIndex(context = this.getScrollContext(), pageCount = this.pageCount(context)) {
        if (context.pageSize <= 0) {
            return 0;
        }
        const scroll = context.vertical ? context.scrollEl.scrollTop : context.scrollEl.scrollLeft;
        if (scroll >= context.maxScroll - context.limitTolerance) {
            return pageCount - 1;
        }
        return Math.min(pageCount - 1, Math.max(0, Math.round(scroll / context.pageSize)));
    },

    // Once per document/layout: an intra-document restore or fragment jump
    // reuses the starts measured after the chapter laid out.
    measurePageStartsIfNeeded() {
        if (!this.measurePageStarts || this.pageStartsMeasured) {
            return;
        }
        this.pageStartsMeasured = true;
        this.notifyPageStarts();
    },

    notifyPageStarts() {
        const context = this.getScrollContext();
        const scroll = context.vertical ? context.scrollEl.scrollTop : context.scrollEl.scrollLeft;
        this.setScrollOffset(context, 0);
        const starts = this.calculatePageStarts();
        this.setScrollOffset(context, scroll);
        window.webkit?.messageHandlers?.pageStarts?.postMessage({
            token: window.hoshiReaderRestoreToken,
            starts: starts
        });
    },

    notifyPageChanged() {
        const context = this.getScrollContext();
        const count = this.pageCount(context);
        window.webkit?.messageHandlers?.pageChanged?.postMessage({
            token: window.hoshiReaderRestoreToken,
            pageIndex: this.currentPageIndex(context, count) + 1,
            pageCount: count
        });
    },

    registerPageTracking() {
        if (!window.webkit?.messageHandlers?.pageChanged) {
            return;
        }
        if (!this.pageTrackingRegistered) {
            this.pageTrackingRegistered = true;
            let frame = null;
            this.getScrollContext().scrollEl.addEventListener('scroll', () => {
                if (frame === null) {
                    frame = requestAnimationFrame(() => {
                        frame = null;
                        this.notifyPageChanged();
                    });
                }
            }, { passive: true });
        }
        this.notifyPageChanged();
    },

    // Spine-local character offset at which each page starts, measured on an
    // unscrolled document laid out exactly like the visible Reader.
    calculatePageStarts() {
        const context = this.getScrollContext();
        const { vertical, pageSize } = context;
        if (pageSize <= 0) {
            return [0];
        }
        const pageCount = this.pageCount(context);
        const starts = new Array(pageCount).fill(null);
        const walker = this.createWalker();
        const range = document.createRange();
        const pageOf = position => Math.min(pageCount - 1, Math.max(0, Math.floor(position / pageSize)));
        let totalChars = 0;
        let node;

        while (node = walker.nextNode()) {
            // The injected reader script lives in the body; it is not chapter
            // text and must not move a page start.
            if (node.parentElement?.closest('script, style')) {
                continue;
            }
            const nodeLen = this.countNativeChars(node.textContent);
            if (!nodeLen) {
                continue;
            }
            const nodeStart = this.nodeStartNativeOffsets.get(node) ?? totalChars;
            totalChars = nodeStart + nodeLen;
            range.selectNodeContents(node);
            for (const rect of range.getClientRects()) {
                if (!rect.width || !rect.height) {
                    continue;
                }
                const page = pageOf(vertical ? rect.top : rect.left);
                if (starts[page] !== null) {
                    continue;
                }
                let low = 0;
                let high = node.textContent.length;
                while (low < high) {
                    const mid = (low + high) >> 1;
                    range.setStart(node, mid);
                    range.setEnd(node, Math.min(mid + 1, node.textContent.length));
                    const charRect = this.getRect(range);
                    if ((vertical ? charRect.top : charRect.left) >= page * pageSize) {
                        high = mid;
                    } else {
                        low = mid + 1;
                    }
                }
                starts[page] = nodeStart + this.countNativeChars(node.textContent.slice(0, low));
                range.selectNodeContents(node);
            }
        }

        for (let page = pageCount - 1; page >= 0; page--) {
            starts[page] ??= starts[page + 1] ?? totalChars;
        }
        for (let page = 1; page < pageCount; page++) {
            starts[page] = Math.max(starts[page], starts[page - 1]);
        }
        return starts;
    },

    forEachContentRect(visitor) {
        const range = document.createRange();
        const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT | NodeFilter.SHOW_ELEMENT, {
            acceptNode: (node) => {
                if (node.nodeType === Node.TEXT_NODE) {
                    const parent = node.parentElement;
                    if (!parent || parent.closest('script, style, noscript, #hoshi-reader-spread-end-spacer')) {
                        return NodeFilter.FILTER_REJECT;
                    }
                    return this.isFurigana(node) || !node.textContent || !node.textContent.trim()
                        ? NodeFilter.FILTER_REJECT
                        : NodeFilter.FILTER_ACCEPT;
                }

                if (node.nodeType === Node.ELEMENT_NODE) {
                    if (node.closest?.('#hoshi-reader-spread-end-spacer')) {
                        return NodeFilter.FILTER_REJECT;
                    }
                    if (node.matches?.('img, svg')) {
                        return NodeFilter.FILTER_ACCEPT;
                    }
                }

                return NodeFilter.FILTER_SKIP;
            }
        });

        let node;
        while (node = walker.nextNode()) {
            if (node.nodeType === Node.TEXT_NODE) {
                range.selectNodeContents(node);
                for (const rect of range.getClientRects()) {
                    if (visitor(rect, node) === false) {
                        return false;
                    }
                }
            } else {
                for (const rect of node.getClientRects()) {
                    if (visitor(rect, node) === false) {
                        return false;
                    }
                }
            }
        }
        return true;
    },

    horizontalContentMetrics(scrollEl) {
        if (this.horizontalContentMetricsCache) {
            return this.horizontalContentMetricsCache;
        }

        const scrollLeft = scrollEl.scrollLeft || 0;
        const metrics = {
            maxEnd: 0,
            terminalOffset: null,
            terminalRect: null
        };
        this.forEachContentRect((rect) => {
            if (Number.isFinite(rect.left) && Number.isFinite(rect.right)) {
                metrics.maxEnd = Math.max(metrics.maxEnd, rect.right + scrollLeft);
                metrics.terminalOffset = ((rect.left + rect.right) / 2) + scrollLeft;
                metrics.terminalRect = {
                    left: rect.left + scrollLeft,
                    right: rect.right + scrollLeft,
                    top: rect.top,
                    bottom: rect.bottom
                };
            }
        });

        this.horizontalContentMetricsCache = metrics;
        return metrics;
    },

    horizontalContentEndOffset(scrollEl) {
        return this.horizontalContentMetrics(scrollEl).maxEnd;
    },

    horizontalTerminalContentOffset(scrollEl) {
        return this.horizontalContentMetrics(scrollEl).terminalOffset;
    },

    visibleContentBounds(scrollEl) {
        if (this.horizontalPageColumns <= 1 || this.isVertical()) {
            return { left: 0, right: window.innerWidth, top: 0, bottom: window.innerHeight };
        }

        const style = window.getComputedStyle(scrollEl);
        return {
            left: parseFloat(style.paddingLeft) || 0,
            right: window.innerWidth - (parseFloat(style.paddingRight) || 0),
            top: 0,
            bottom: window.innerHeight
        };
    },

    rectIntersectsViewport(rect, bounds) {
        const visibleBounds = bounds || { left: 0, right: window.innerWidth, top: 0, bottom: window.innerHeight };
        return Number.isFinite(rect.left)
            && Number.isFinite(rect.right)
            && Number.isFinite(rect.top)
            && Number.isFinite(rect.bottom)
            && rect.right > visibleBounds.left
            && rect.left < visibleBounds.right
            && rect.bottom > visibleBounds.top
            && rect.top < visibleBounds.bottom;
    },

    hasTerminalContentInViewport(context) {
        const terminalRect = context.contentMetrics?.terminalRect;
        if (!terminalRect) {
            return false;
        }

        const scrollLeft = context.scrollEl.scrollLeft || 0;
        return this.rectIntersectsViewport({
            left: terminalRect.left - scrollLeft,
            right: terminalRect.right - scrollLeft,
            top: terminalRect.top,
            bottom: terminalRect.bottom
        }, context.visibleBounds);
    },

    hasVisibleContentInViewport(context) {
        let visible = false;
        this.forEachContentRect((rect) => {
            if (this.rectIntersectsViewport(rect, context.visibleBounds)) {
                visible = true;
                return false;
            }
        });

        return visible;
    },

    ensureHorizontalSpreadScrollExtent(maxScroll, viewportSize) {
        const spacerID = 'hoshi-reader-spread-end-spacer';
        document.getElementById(spacerID)?.remove();
        if (maxScroll <= 0 || viewportSize <= 0) {
            return;
        }

        const requiredEnd = maxScroll + viewportSize;
        const currentEnd = Math.max(
            document.documentElement.scrollWidth,
            document.body.scrollWidth,
            window.innerWidth
        );
        if (currentEnd >= requiredEnd - 1) {
            return;
        }

        const spacer = document.createElement('div');
        spacer.id = spacerID;
        spacer.setAttribute('aria-hidden', 'true');
        spacer.style.position = 'absolute';
        spacer.style.left = `${requiredEnd - 1}px`;
        spacer.style.top = '0';
        spacer.style.width = '1px';
        spacer.style.height = '1px';
        spacer.style.opacity = '0';
        spacer.style.pointerEvents = 'none';
        spacer.style.userSelect = 'none';
        document.body.appendChild(spacer);
    },

    getScrollContext() {
        var vertical = this.isVertical();
        var scrollEl = document.body;
        var viewportSize = vertical ? this.pageHeight : this.pageWidth;
        var scrollViewportSize = vertical ? (scrollEl.clientHeight || window.innerHeight) : (scrollEl.clientWidth || window.innerWidth);
        var scrollStartPadding = vertical ? 0 : (parseFloat(window.getComputedStyle(scrollEl).paddingLeft) || 0);
        var scrollEndPadding = vertical ? 0 : (parseFloat(window.getComputedStyle(scrollEl).paddingRight) || 0);
        var pageSize = vertical ? this.pageHeight : this.pageWidth;
        if (this.horizontalPageColumns > 1 && !vertical && this.horizontalSpreadPageSize > 0) {
            pageSize = this.horizontalSpreadPageSize;
        }
        var totalSize = vertical ? scrollEl.scrollHeight : scrollEl.scrollWidth;
        var rawMaxScroll = Math.max(0, totalSize - viewportSize);
        var maxScroll = rawMaxScroll;
        var limitTolerance = 1;
        var contentMetrics = null;
        var visibleBounds = { left: 0, right: window.innerWidth, top: 0, bottom: window.innerHeight };
        if (pageSize > 0 && this.horizontalPageColumns > 1 && !vertical) {
            contentMetrics = this.horizontalContentMetrics(scrollEl);
            visibleBounds = this.visibleContentBounds(scrollEl);
            maxScroll = Math.floor(Math.max(0, contentMetrics.maxEnd - 1) / pageSize) * pageSize;
            this.ensureHorizontalSpreadScrollExtent(maxScroll, scrollViewportSize + scrollStartPadding + scrollEndPadding);
            limitTolerance = Math.max(1, scrollStartPadding + scrollEndPadding + 1);
        }
        return { vertical, scrollEl, pageSize, viewportSize, maxScroll, limitTolerance, contentMetrics, visibleBounds };
    },
    
    setScrollOffset(context, scroll) {
        var clampedScroll = Math.min(Math.max(0, scroll), context.maxScroll);
        if (context.vertical) {
            context.scrollEl.scrollTop = clampedScroll;
        } else {
            context.scrollEl.scrollLeft = clampedScroll;
        }
        return context.vertical ? context.scrollEl.scrollTop : context.scrollEl.scrollLeft;
    },
    
    alignToPage(context, anchor) {
        if (context.pageSize <= 0) {
            return 0;
        }
        var pageIndex = Math.floor(Math.max(0, anchor) / context.pageSize);
        return Math.min(Math.max(0, pageIndex * context.pageSize), context.maxScroll);
    },
    
    paginate(direction) {
        var context = this.getScrollContext();
        if (context.pageSize <= 0) return "limit";
        var currentScroll = context.vertical ? context.scrollEl.scrollTop : context.scrollEl.scrollLeft;

        if (direction === "forward") {
            if (this.horizontalPageColumns > 1 && !context.vertical && this.hasTerminalContentInViewport(context)) {
                this.horizontalTerminalPageTarget = null;
                return "limit";
            }
            if (this.horizontalTerminalPageTarget && currentScroll > this.horizontalTerminalPageTarget.before + 1) {
                this.horizontalTerminalPageTarget = null;
                return "limit";
            }
            if (currentScroll >= (context.maxScroll - context.limitTolerance)) {
                this.horizontalTerminalPageTarget = null;
                return "limit";
            }

            var targetScroll = Math.min(currentScroll + context.pageSize, context.maxScroll);
            if (targetScroll < (context.maxScroll - 1)) {
                targetScroll = Math.round(targetScroll / context.pageSize) * context.pageSize;
            }
            const isTerminalTarget = targetScroll >= (context.maxScroll - context.limitTolerance);
            if (this.horizontalPageColumns > 1 && !context.vertical && isTerminalTarget) {
                if ((context.contentMetrics?.maxEnd || 0) <= currentScroll + context.viewportSize + context.limitTolerance) {
                    this.horizontalTerminalPageTarget = null;
                    return "limit";
                }
            }
            var actualScroll = this.setScrollOffset(context, targetScroll);
            window.lastPageScroll = actualScroll;
            if (isTerminalTarget && !this.hasVisibleContentInViewport(context)) {
                this.setScrollOffset(context, currentScroll);
                window.lastPageScroll = currentScroll;
                this.horizontalTerminalPageTarget = null;
                return "limit";
            }
            if (targetScroll >= (context.maxScroll - context.limitTolerance) && actualScroll <= currentScroll + 1) {
                this.horizontalTerminalPageTarget = null;
                return "limit";
            }
            if (this.horizontalPageColumns > 1 && !context.vertical && isTerminalTarget) {
                this.horizontalTerminalPageTarget = { before: currentScroll, target: targetScroll };
            } else {
                this.horizontalTerminalPageTarget = null;
            }
            return "scrolled";
        }

        this.horizontalTerminalPageTarget = null;
        if (currentScroll <= 1) {
            return "limit";
        }

        var targetScroll = Math.round((currentScroll - context.pageSize) / context.pageSize) * context.pageSize;
        window.lastPageScroll = this.setScrollOffset(context, targetScroll);
        return "scrolled";
    },
    
    scrollToRange(range) {
        const context = this.getScrollContext();
        if (context.pageSize <= 0) {
            return false;
        }
        
        this.horizontalTerminalPageTarget = null;
        const rect = this.getRect(range);
        const currentScroll = context.vertical ? context.scrollEl.scrollTop : context.scrollEl.scrollLeft;
        const anchor = (context.vertical ? (rect.top + rect.bottom) / 2 : (rect.left + rect.right) / 2) + currentScroll;
        const targetScroll = this.alignToPage(context, anchor);
        
        if (targetScroll === currentScroll) {
            return false;
        }
        
        window.lastPageScroll = targetScroll;
        this.setScrollOffset(context, targetScroll);
        requestAnimationFrame(() => {
            this.setScrollOffset(context, targetScroll);
        });
        
        return true;
    },
    
    highlightSasayakiCue(cueId, reveal) {
        this.clearSasayakiCue();
        
        const wrappers = this.cueWrappers.get(cueId);
        if (!wrappers?.length) {
            return null;
        }
        
        this.activeCueId = cueId;
        wrappers.forEach(wrapper => wrapper.classList.add('hoshi-sasayaki-active'));
        
        if (reveal) {
            const range = document.createRange();
            range.selectNodeContents(wrappers[0]);
            if (this.scrollToRange(range)) {
                return this.calculateProgress();
            }
        }
        
        return null;
    },
    
    async restoreProgress(progress, reportPageProgress = false) {
        await document.fonts.ready;
        this.measurePageStartsIfNeeded();
        this.horizontalTerminalPageTarget = null;
        var context = this.getScrollContext();
        
        if (context.pageSize <= 0) {
            this.registerSnapScroll(0);
            this.notifyRestoreComplete();
            return;
        }
        
        if (progress <= 0) {
            this.setScrollOffset(context, 0);
            this.registerSnapScroll(0);
            this.notifyRestoreComplete();
            return;
        }
        
        if (progress >= 0.99) {
            var lastPage = Math.floor(context.maxScroll / context.pageSize) * context.pageSize;
            if (this.horizontalPageColumns > 1 && !context.vertical) {
                const terminalOffset = this.horizontalTerminalContentOffset(context.scrollEl);
                if (terminalOffset !== null) {
                    lastPage = this.alignToPage(context, terminalOffset);
                }
            }
            lastPage = Math.max(0, lastPage);
            this.setScrollOffset(context, lastPage);
            requestAnimationFrame(() => {
                let actualLastPage = this.setScrollOffset(context, lastPage);
                // Publisher layout can leave a blank column after the last illustration.
                while (actualLastPage > 0 && !this.hasVisibleContentInViewport(context)) {
                    actualLastPage = this.setScrollOffset(context, actualLastPage - context.pageSize);
                }
                this.registerSnapScroll(actualLastPage);
                requestAnimationFrame(() => this.notifyRestoreComplete(false, reportPageProgress));
            });
            return;
        }
        
        var walker = this.createWalker();
        var totalChars = 0;
        var node;
        
        while (node = walker.nextNode()) {
            totalChars += this.countChars(node.textContent);
        }
        
        if (totalChars <= 0) {
            this.registerSnapScroll(0);
            this.notifyRestoreComplete();
            return;
        }
        
        var targetCharCount = Math.ceil(totalChars * progress);
        var runningSum = 0;
        var targetNode = null;
        var targetOffset = 0;
        
        walker = this.createWalker();
        while (node = walker.nextNode()) {
            var nodeLength = this.countChars(node.textContent);
            if (runningSum + nodeLength > targetCharCount) {
                targetNode = node;
                targetOffset = targetCharCount - runningSum;
                break;
            }
            runningSum += nodeLength;
        }
        
        if (targetNode) {
            var range = this.rangeForCharacter(targetNode, targetOffset);
            var rect = this.getRect(range);
            var anchor = (context.vertical ? rect.top : rect.left) + (context.vertical ? context.scrollEl.scrollTop : context.scrollEl.scrollLeft);
            var targetScroll = this.alignToPage(context, anchor);
            
            this.setScrollOffset(context, targetScroll);
            requestAnimationFrame(() => {
                this.setScrollOffset(context, targetScroll);
                this.registerSnapScroll(targetScroll);
            });
        } else {
            this.registerSnapScroll(0);
        }
        
        requestAnimationFrame(() => {
            requestAnimationFrame(() => this.notifyRestoreComplete());
        });
    },
    
    async jumpToFragment(fragment) {
        await document.fonts.ready;
        this.measurePageStartsIfNeeded();
        var context = this.getScrollContext();
        var target = fragment && (document.getElementById(fragment) || document.getElementsByName(fragment)[0]);
        
        // A missing or non-rendered anchor leaves a fresh chapter at its start.
        if (context.pageSize <= 0 || !target || !target.getClientRects().length) {
            this.registerSnapScroll(0);
            this.notifyRestoreComplete();
            return false;
        }
        
        var rect = this.getRect(target);
        var currentScroll = context.vertical ? context.scrollEl.scrollTop : context.scrollEl.scrollLeft;
        var anchor = (context.vertical ? rect.top : rect.left) + currentScroll;
        var targetScroll = this.alignToPage(context, anchor);
        
        this.setScrollOffset(context, targetScroll);
        
        requestAnimationFrame(() => {
            this.setScrollOffset(context, targetScroll);
            this.registerSnapScroll(targetScroll);
            requestAnimationFrame(() => this.notifyRestoreComplete(true));
        });
        
        return true;
    }
});
