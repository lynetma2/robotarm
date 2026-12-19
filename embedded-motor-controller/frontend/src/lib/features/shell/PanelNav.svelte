<script lang="ts">
    import {
        Root as Tabs,
        List as TabsList,
        Trigger as TabsTrigger,
    } from '$lib/components/ui/tabs';

    import { PANELS, type PanelId } from './panels';
    import { router } from './router.svelte';

    let { desktop }: { desktop: boolean } = $props();

    let scrollEl = $state<HTMLDivElement | null>(null);

    // Keep the active tab visible when the row is narrower than the tabs.
    $effect(() => {
        const id = router.active;
        const box = scrollEl;

        if (!box) return;
        if (box.scrollWidth <= box.clientWidth) return;

        const tab = box.querySelector<HTMLElement>('[data-state="active"]');
        if (!tab) return;

        const tabRect = tab.getBoundingClientRect();
        const boxRect = box.getBoundingClientRect();
        const delta = tabRect.left - boxRect.left - (box.clientWidth - tabRect.width) / 2;

        box.scrollTo({
            left: box.scrollLeft + delta,
            behavior: 'smooth',
        });
    });

    function select(value: string) {
        const id = value as PanelId;

        router.navigate(id);

        if (desktop) {
            document
                .getElementById(`panel-${id}`)
                ?.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
        }
    }
</script>

<Tabs value={router.active} onValueChange={select}>
    <div class="panel-nav border-b">
        <div class="flex md:justify-center">
            <div bind:this={scrollEl} class="max-w-full overflow-x-auto">
                <TabsList>
                    {#each PANELS as panel (panel.id)}
                        <TabsTrigger
                                value={panel.id}
                                id={`tab-${panel.id}`}
                                aria-controls={`panel-${panel.id}`}
                                title={desktop ? `Focus ${panel.label}` : panel.purpose}
                        >
                            {panel.label}
                        </TabsTrigger>
                    {/each}
                </TabsList>
            </div>
        </div>
    </div>
</Tabs>