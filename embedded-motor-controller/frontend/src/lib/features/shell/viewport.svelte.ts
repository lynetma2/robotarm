/** Four columns need roughly this much width to stay readable. */
export const DESKTOP_QUERY = '(min-width: 1280px)';

class Viewport {
    desktop = $state(false);

    private stop: (() => void) | null = null;

    start(): void {
        if (this.stop) return;

        const query = window.matchMedia(DESKTOP_QUERY);
        const sync = () => {
            this.desktop = query.matches;
        };

        sync();
        query.addEventListener('change', sync);

        this.stop = () => query.removeEventListener('change', sync);
    }

    dispose(): void {
        this.stop?.();
        this.stop = null;
    }
}

export const viewport = new Viewport();