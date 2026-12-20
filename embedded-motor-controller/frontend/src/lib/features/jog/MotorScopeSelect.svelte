<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';
    import * as ToggleGroup from '$lib/components/ui/toggle-group';

    import { jogState } from './jog-state.svelte';
    import type { ScopeKey } from './jog.types';

    const options: { key: ScopeKey; label: string }[] = [
        { key: 'm1', label: 'M1' },
        { key: 'm2', label: 'M2' },
        { key: 'both', label: 'BOTH' },
    ];

    const itemClass =
        'h-7 rounded-md! px-3 text-xs font-semibold ' +
        'data-[state=on]:bg-primary data-[state=on]:text-primary-foreground';

    function onChange(value: string) {
        // A motor must always be selected; ignore the deselect click.
        if (!value) return;

        jogState.setScope(value as ScopeKey);
    }
</script>

<ToggleGroup.Root
        type="single"
        value={jogState.scope}
        onValueChange={onChange}
        disabled={!deviceState.connected}
        aria-label="Jog target"
        class="gap-1 rounded-none bg-transparent p-0 shadow-none"
>
    {#each options as option (option.key)}
        <ToggleGroup.Item value={option.key} class={itemClass}>
            {option.label}
        </ToggleGroup.Item>
    {/each}
</ToggleGroup.Root>