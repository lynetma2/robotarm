<script lang="ts">
    import { onMount } from 'svelte';

    import { PANELS } from './panels';
    import { router } from './router.svelte';
    import { viewport } from './viewport.svelte';

    const activePanel = $derived(
        PANELS.find((panel) => panel.id === router.active) ?? PANELS[0],
    );

    onMount(() => {
        router.start();
        viewport.start();

        return () => {
            router.dispose();
            viewport.dispose();
        };
    });
</script>

{#if viewport.desktop}
    <div class="grid grid-cols-4 items-start gap-6">
        {#each PANELS as panel (panel.id)}
            {@const Panel = panel.component}
            {@const focused = router.active === panel.id}

            <div
                    id={`panel-${panel.id}`}
                    role="tabpanel"
                    aria-labelledby={`tab-${panel.id}`}
                    tabindex="0"
                    class="min-w-0 scroll-mt-24 space-y-3 rounded-lg p-3 transition-colors
                           focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring
                           {focused ? 'bg-muted/40 ring-1 ring-border' : ''}"
            >
                <header class="space-y-0.5">
                    <h2 class="text-sm font-semibold tracking-tight">
                        {panel.label}
                    </h2>

                    <p class="text-xs text-muted-foreground">
                        {panel.purpose}
                    </p>
                </header>

                <Panel />
            </div>
        {/each}
    </div>
{:else}
    {@const Panel = activePanel.component}

    <div
            id={`panel-${activePanel.id}`}
            role="tabpanel"
            aria-labelledby={`tab-${activePanel.id}`}
            tabindex="0"
            class="min-w-0 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
    >
        <Panel />
    </div>
{/if}