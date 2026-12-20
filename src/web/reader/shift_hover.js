//
//  shift_hover.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

// The reader-only Shift hover lookup, added to the hoshiSelection object that
// selection.js defines; the dictionary popup loads selection.js without it.
Object.assign(window.hoshiSelection, {
    shiftKeyPressed: false,
    hoverTimer: null,
    lastPointer: null,
    shiftHoverConfig: null,

    selectTextIfAllowed(x, y, maxLength, requireShift) {
        if (requireShift && !this.shiftKeyPressed) {
            this.clearSelection();
            return null;
        }
        return this.selectTextAtPoint(x, y, maxLength, true);
    },

    triggerShiftHoverLookup() {
        if (!this.shiftHoverConfig || !this.lastPointer || !this.shiftKeyPressed) {
            return;
        }

        if (this.hoverTimer) {
            clearTimeout(this.hoverTimer);
        }

        const { maxLength, hoverDelayMs } = this.shiftHoverConfig;
        const { x, y } = this.lastPointer;
        this.hoverTimer = setTimeout(() => {
            if (!this.shiftKeyPressed) {
                return;
            }
            this.selectTextAtPoint(x, y, maxLength, false);
        }, hoverDelayMs);
    },

    registerModifierTracking() {
        if (window.hoshiModifierTrackingRegistered) {
            return;
        }
        window.hoshiModifierTrackingRegistered = true;

        const updateModifierState = (pressed) => {
            this.shiftKeyPressed = pressed;
        };

        document.addEventListener('keydown', (event) => {
            if (event.key === 'Shift') {
                updateModifierState(true);
                this.triggerShiftHoverLookup();
            }
        }, true);

        document.addEventListener('keyup', (event) => {
            if (event.key === 'Shift') {
                updateModifierState(false);
            }
        }, true);

        window.addEventListener('blur', () => updateModifierState(false));
        document.addEventListener('visibilitychange', () => {
            if (document.hidden) {
                updateModifierState(false);
            }
        });
    },

    registerShiftHoverLookup(maxLength, hoverDelayMs) {
        if (window.hoshiShiftHoverLookupRegistered) {
            return;
        }
        window.hoshiShiftHoverLookupRegistered = true;
        this.shiftHoverConfig = { maxLength, hoverDelayMs };
        this.setNativeShiftPressed = (pressed) => {
            const wasPressed = this.shiftKeyPressed;
            this.shiftKeyPressed = Boolean(pressed);
            if (!this.shiftKeyPressed) {
                if (this.hoverTimer) {
                    clearTimeout(this.hoverTimer);
                    this.hoverTimer = null;
                }
                return;
            }
            if (!wasPressed) {
                this.triggerShiftHoverLookup();
            }
        };

        document.addEventListener('mousemove', (event) => {
            this.lastPointer = { x: event.clientX, y: event.clientY };
            this.shiftKeyPressed = event.shiftKey;
            if (!this.shiftKeyPressed) {
                return;
            }

            const target = event.target?.nodeType === Node.TEXT_NODE ? event.target.parentElement : event.target;
            if (!target || !target.closest('body')) {
                return;
            }

            this.triggerShiftHoverLookup();
        }, true);
    }
});
