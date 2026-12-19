import { DEFAULT_PANEL, PANELS, type PanelId } from './panels';

function parseHash(hash: string): PanelId {
    const id = hash.replace(/^#\/?/, '').trim();
    return PANELS.some((panel) => panel.id === id)
        ? (id as PanelId)
        : DEFAULT_PANEL;
}

class Router {
    active = $state<PanelId>(DEFAULT_PANEL);

    private stop: (() => void) | null = null;

    start(): void {
        if (this.stop) return;

        const sync = () => {
            this.active = parseHash(window.location.hash);
        };

        sync();
        window.addEventListener('hashchange', sync);

        this.stop = () => window.removeEventListener('hashchange', sync);
    }

    navigate(id: PanelId): void {
        window.location.hash = `/${id}`;
    }

    dispose(): void {
        this.stop?.();
        this.stop = null;
    }
}

export const router = new Router();