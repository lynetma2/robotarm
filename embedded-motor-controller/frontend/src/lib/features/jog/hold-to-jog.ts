import { jogState } from './jog-state.svelte';
import type { JogDirection } from './jog.types';

/**
 * Hold-to-jog for one momentary button.
 *
 * `click` cannot express "hold" — it fires once, on release — so a momentary
 * jog needs the press to start and the release to stop. The press is handled
 * per button below; the release is handled once, globally, further down.
 */
export function createHoldHandlers(direction: JogDirection) {
    return {
        onpointerdown() {
            jogState.begin(direction);
        },

        onkeydown(event: KeyboardEvent) {
            if (event.repeat) return;
            if (event.key !== ' ' && event.key !== 'Enter') return;

            event.preventDefault();
            jogState.begin(direction);
        },

        onkeyup(event: KeyboardEvent) {
            if (event.key !== ' ' && event.key !== 'Enter') return;

            jogState.end();
        },

        // Long-press on touch must not open the context menu.
        oncontextmenu(event: MouseEvent) {
            event.preventDefault();
        },
    };
}

// Registered once for the whole app: releasing the pointer anywhere stops a
// momentary jog. `end()` returns early when nothing is held, so ordinary
// clicks elsewhere are unaffected.
window.addEventListener('pointerup', () => jogState.end());
window.addEventListener('pointercancel', () => jogState.end());