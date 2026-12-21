
<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';
    import * as ToggleGroup from '$lib/components/ui/toggle-group';

    import { motionState } from './motion-state.svelte';
    import type { ScopeKey } from './motion.types';

    const options: { key: ScopeKey; label: string }[] = [
        { key: 'm1', label: 'M1' },
        { key: 'm2', label: 'M2' },
        { key: 'both', label: 'BOTH' },
    ];

    const itemClass =
        'h-7 rounded-md! px-3 text-xs font-semibold ' +
        'data-[state=on]:bg-primary data-[state=on]:text-primary-foreground';

    function onChange(value: string) {
        if (!value) return;

        motionState.setScope(value as ScopeKey);
    }
</script>

<ToggleGroup.Root
        type="single"
        value={motionState.scope}
        onValueChange={onChange}
        disabled={!deviceState.connected || motionState.isMoving}
        aria-label="Motor target"
        class="gap-1 rounded-none bg-transparent p-0 shadow-none"
>
    {#each options as option (option.key)}
        <ToggleGroup.Item
                value={option.key}
                class={itemClass}
        >
            {option.label}
        </ToggleGroup.Item>
    {/each}
</ToggleGroup.Root>
