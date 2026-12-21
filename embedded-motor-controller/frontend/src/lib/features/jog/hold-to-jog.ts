import { motionState } from './motion-state.svelte';
import type { JogDirection } from './motion.types';

export function createHoldHandlers(direction: JogDirection) {
    return {
        onpointerdown() {
            motionState.beginJog(direction);
        },

        onkeydown(event: KeyboardEvent) {
            if (event.repeat) return;

            if (event.key !== ' ' && event.key !== 'Enter') {
                return;
            }

            event.preventDefault();
            motionState.beginJog(direction);
        },

        onkeyup(event: KeyboardEvent) {
            if (event.key !== ' ' && event.key !== 'Enter') {
                return;
            }

            motionState.endJog();
        },

        oncontextmenu(event: MouseEvent) {
            event.preventDefault();
        },
    };
}