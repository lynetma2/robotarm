
<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';
    import * as ToggleGroup from '$lib/components/ui/toggle-group';

    import { motionState } from './motion-state.svelte';
    import type { DegreeMode } from './motion.types';

    const options: { key: DegreeMode; label: string }[] = [
        { key: 'moveTo', label: 'Move to degree' },
        { key: 'moveAmount', label: 'Move amount of degrees' },
    ];

    const itemClass =
        'h-7 rounded-md! px-3 text-xs font-semibold ' +
        'data-[state=on]:bg-primary data-[state=on]:text-primary-foreground';

    function onChange(value: string) {
        if (!value) return;

        motionState.setDegreeMode(value as DegreeMode);
    }
</script>

<ToggleGroup.Root
        type="single"
        value={motionState.degree.mode}
        onValueChange={onChange}
        disabled={!deviceState.connected || motionState.isMoving}
        aria-label="Degree movement mode"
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
