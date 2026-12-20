<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';
    import * as ToggleGroup from '$lib/components/ui/toggle-group';

    import { jogState } from './jog-state.svelte';
    import type {DegreeScopeKey, ScopeKey} from './jog.types';

    const options: { key: DegreeScopeKey; label: string }[] = [
        { key: 'moveTo', label: 'Move to degree' },
        { key: 'moveAmount', label: 'Move amount of degrees' }
    ];

    const itemClass =
        'h-7 rounded-md! px-3 text-xs font-semibold ' +
        'data-[state=on]:bg-primary data-[state=on]:text-primary-foreground';

    function onChange(value: string) {
        // A motor must always be selected; ignore the deselect click.
        if (!value) return;

        jogState.setDegreeScope(value as DegreeScopeKey);
    }
</script>

<ToggleGroup.Root
        type="single"
        value={jogState.degreeScope}
        onValueChange={onChange}
        disabled={!deviceState.connected}
        aria-label="Degree scope"
        class="gap-1 rounded-none bg-transparent p-0 shadow-none"
>
    {#each options as option (option.key)}
        <ToggleGroup.Item value={option.key} class={itemClass}>
            {option.label}
        </ToggleGroup.Item>
    {/each}
</ToggleGroup.Root>