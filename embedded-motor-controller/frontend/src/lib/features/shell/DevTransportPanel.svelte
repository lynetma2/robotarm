<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';
    import { rebootDevice } from '$lib/device/device-runtime';
    import type { MockTransport } from '$lib/device/transports/mock-transport';

    import { Button } from '$lib/components/ui/button';

    let { transport }: { transport: MockTransport | null } = $props();

    let expanded = $state(true);
</script>

{#if transport}
    <div
            class="fixed bottom-4 right-4 z-50 rounded-lg border bg-card shadow-lg"
            role="region"
            aria-label="Mock transport controls"
    >
        <button
                type="button"
                class="flex w-full items-center gap-2 px-3 py-2 text-xs font-semibold text-muted-foreground"
                aria-expanded={expanded}
                onclick={() => (expanded = !expanded)}
        >
            <span class="inline-block size-2 rounded-full {deviceState.connected ? 'bg-primary' : 'bg-destructive'}"></span>

            Mock · {deviceState.status}

            <span class="ml-auto">{expanded ? '▾' : '▸'}</span>
        </button>

        {#if expanded}
            <div class="grid w-56 grid-cols-2 gap-2 border-t p-3">
                <Button
                        size="sm"
                        variant="outline"
                        onclick={() => transport.dropLink()}
                        disabled={!deviceState.connected}
                >
                    Drop link
                </Button>

                <Button
                        size="sm"
                        variant="outline"
                        onclick={() => transport.restoreLink()}
                        disabled={deviceState.connected}
                >
                    Restore
                </Button>

                <Button
                        size="sm"
                        variant="outline"
                        class="col-span-2"
                        onclick={() => rebootDevice()}
                        disabled={!deviceState.connected}
                >
                    Simulate reboot
                </Button>
            </div>
        {/if}
    </div>
{/if}