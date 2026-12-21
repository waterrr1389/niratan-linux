//
//  popup_layout.js
//  Niratan
//
//  Copyright © 2026 Manhhao.
//  Copyright © 2023-2025 Yomitan Authors.
//  Copyright © 2021-2022 Yomichan Authors.
//  SPDX-License-Identifier: GPL-3.0-or-later
//

const HAS_NATIVE_MASONRY = CSS.supports('display', 'grid-lanes');
let masonryRaf = null;
let masonryObserver = null;

function masonryGap() {
    const value = parseFloat(
        getComputedStyle(document.documentElement).getPropertyValue('--popup-space-5')
    );
    return Number.isFinite(value) ? value : 5;
}

function layoutMasonry() {
    if (!window.twoColumnLayout || HAS_NATIVE_MASONRY) {
        return;
    }
    const gap = masonryGap();
    document.querySelectorAll('#entries-container .glossary-sections:not(.single-section)').forEach(section => {
        const columnWidth = (section.clientWidth - gap) / 2;
        const columnHeights = [0, 0];
        [...section.children].forEach(item => {
            const column = columnHeights[0] <= columnHeights[1] ? 0 : 1;
            const x = column * (columnWidth + gap);
            const y = columnHeights[column];
            item.style.width = `${columnWidth}px`;
            item.style.transform = `translate(${x}px, ${y}px)`;
            item.style.visibility = 'visible';
            columnHeights[column] += item.offsetHeight + gap;
        });
        section.style.height = `${Math.max(columnHeights[0], columnHeights[1]) - gap}px`;
    });
}

function scheduleMasonry() {
    if (!window.twoColumnLayout || HAS_NATIVE_MASONRY || masonryRaf) {
        return;
    }
    masonryRaf = requestAnimationFrame(() => {
        masonryRaf = null;
        layoutMasonry();
        syncButtonFrames();
    });
}

function observeMasonry(root) {
    if (!window.twoColumnLayout || HAS_NATIVE_MASONRY || root.classList.contains('single-section')) {
        return;
    }
    if (!masonryObserver) {
        masonryObserver = new ResizeObserver(scheduleMasonry);
    }
    [...root.children].forEach(item => masonryObserver.observe(item));
    scheduleMasonry();
}

function resetMasonryStyles() {
    if (masonryRaf) {
        cancelAnimationFrame(masonryRaf);
        masonryRaf = null;
    }
    if (masonryObserver) {
        masonryObserver.disconnect();
    }
    masonryObserver = null;
    document.querySelectorAll('#entries-container .glossary-sections').forEach(section => {
        section.style.height = '';
        [...section.children].forEach(item => {
            item.style.width = '';
            item.style.transform = '';
            item.style.visibility = '';
        });
    });
}

function applyTwoColumnLayout(enabled) {
    window.twoColumnLayout = Boolean(enabled);
    document.getElementById('popup-two-column-layout')?.remove();
    resetMasonryStyles();

    if (!window.twoColumnLayout) {
        requestAnimationFrame(syncButtonFrames);
        return;
    }

    const layoutStyle = document.createElement('style');
    layoutStyle.id = 'popup-two-column-layout';
    layoutStyle.textContent = `
        .glossary-sections {
            ${HAS_NATIVE_MASONRY
            ? `display: grid-lanes;
            grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
            gap: var(--popup-space-5);
            align-items: start;`
            : `position: relative;`}
            margin-top: var(--popup-space-8);
        }
        .glossary-sections:not(.single-section) > .glossary-group {
            margin-top: 0;
        }
        ${HAS_NATIVE_MASONRY ? '' : `
        .glossary-sections:not(.single-section) > .glossary-group {
            position: absolute;
            left: 0;
            top: 0;
            visibility: hidden;
        }
        `}
        .glossary-sections.single-section {
            display: block;
        }
    `;
    document.body.appendChild(layoutStyle);
    document.querySelectorAll('#entries-container .glossary-sections').forEach(observeMasonry);
    requestAnimationFrame(syncButtonFrames);
}

window.hoshiSetTwoColumnLayout = (enabled) => {
    applyTwoColumnLayout(enabled);
};

window.addEventListener('resize', () => {
    requestAnimationFrame(syncButtonFrames);
    scheduleMasonry();
});

document.addEventListener('toggle', () => {
    requestAnimationFrame(syncButtonFrames);
    scheduleMasonry();
}, true);

document.querySelector('.overlay-close')?.addEventListener('click', closeOverlay);

