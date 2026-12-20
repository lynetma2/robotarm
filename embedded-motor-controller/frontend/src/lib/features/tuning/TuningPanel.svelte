<script lang="ts">
    import {deviceState} from '$lib/device/device-state.svelte';

    import {Badge} from '$lib/components/ui/badge';
    import {Button} from '$lib/components/ui/button';
    import {Card, CardContent, CardDescription, CardFooter, CardHeader, CardTitle} from '$lib/components/ui/card';
    import {Input} from '$lib/components/ui/input';
    import {Label} from '$lib/components/ui/label';
    import {Separator} from '$lib/components/ui/separator';
    import {Switch} from '$lib/components/ui/switch';
    import * as Select from '$lib/components/ui/select';

    import {tuningState} from './tuning-state.svelte';
    import {
        ADVANCED_TMC_FIELDS,
        LIMIT_FIELDS,
        MICROSTEP_OPTIONS,
        TMC_FIELDS,
        TODO_TMC_FIELDS,
        type TuningFieldDef,
        type LimitKey,
        type TmcKey,
    } from './tuning.types';

    const motors = $derived(deviceState.config?.motors ?? []);

    function maxRpsFor(index: number): number {
        const draft = tuningState.draft(index);
        const motor = deviceState.motor(index);
        if (!draft || !motor) return 0;

        const divisor =
            draft.tmc.microsteps *
            motor.mechanics.full_steps_per_rev *
            motor.mechanics.gear_ratio;

        return draft.limits.max_speed_usteps_s / divisor;
    }

    function onLimitInput(index: number, key: LimitKey, event: Event) {
        const raw = (event.currentTarget as HTMLInputElement).value;
        const parsed = Number(raw);
        if (raw !== '' && Number.isFinite(parsed)) tuningState.setLimit(index, key, parsed);
    }

    function onLimitBlur(index: number, key: LimitKey, event: Event) {
        const value = tuningState.draft(index)?.limits[key];
        (event.currentTarget as HTMLInputElement).value = value === undefined ? '' : String(value);
    }

    function onTmcInput(index: number, key: TmcKey, event: Event) {
        const raw = (event.currentTarget as HTMLInputElement).value;
        const parsed = Number(raw);
        if (raw !== '' && Number.isFinite(parsed)) tuningState.setTmc(index, key, parsed);
    }

    function onTmcBlur(index: number, key: TmcKey, event: Event) {
        const value = tuningState.draft(index)?.tmc[key];
        (event.currentTarget as HTMLInputElement).value =
            typeof value === 'number' ? String(value) : '';
    }
</script>

{#if motors.length === 0}
    <p class="text-sm text-muted-foreground">
        No configuration loaded.
    </p>
{:else}
    <div class="space-y-4">
        {#each motors as motor (motor.index)}
            {@const draft = tuningState.draft(motor.index)}
            {@const dirty = tuningState.isDirty(motor.index)}

            <Card>
                <CardHeader>
                    <div class="flex flex-wrap items-center gap-2">
                        <CardTitle>Motor {motor.index + 1}</CardTitle>
                        <span class="flex-1"></span>
                        <Badge variant="secondary" class="font-mono">
                            {maxRpsFor(motor.index).toFixed(2)} RPS max
                        </Badge>
                    </div>
                    <CardDescription>
                        Limits apply immediately. Driver writes need an idle motor.
                    </CardDescription>
                </CardHeader>

                {#if draft}
                    <CardContent class="space-y-5">
                        <div class="space-y-2">
                            <h3 class="text-xs font-semibold tracking-wide text-muted-foreground">
                                Motion
                            </h3>
                            <div class="grid grid-cols-2 gap-3">
                                {#each LIMIT_FIELDS as field (field.key)}
                                    <div class="space-y-1">
                                        <Label
                                                for={`lim-${motor.index}-${field.key}`}
                                                class="text-[10px] font-semibold tracking-wide text-muted-foreground"
                                        >
                                            {field.label}
                                        </Label>
                                        <Input
                                                id={`lim-${motor.index}-${field.key}`}
                                                type="number"
                                                step={field.step ?? '1'}
                                                value={draft.limits[field.key]}
                                                class="tabular-nums {tuningState.isLimitChanged(motor.index, field.key) ? 'border-primary' : ''}"
                                                oninput={(event) => onLimitInput(motor.index, field.key, event)}
                                                onblur={(event) => onLimitBlur(motor.index, field.key, event)}
                                        />
                                    </div>
                                {/each}
                            </div>
                        </div>

                        <Separator/>

                        <div class="space-y-3">
                            <h3 class="text-xs font-semibold tracking-wide text-muted-foreground">
                                Driver &amp; current
                            </h3>

                            <div class="grid grid-cols-2 gap-3">
                                {#each TMC_FIELDS as field (field.key)}
                                    {#if field.kind === 'toggle'}
                                        <div class="flex items-center justify-between gap-2 rounded-md border px-3 py-2">
                                            <Label
                                                    for={`tmc-${motor.index}-${field.key}`}
                                                    class="text-xs"
                                            >
                                                {field.label}
                                            </Label>
                                            <Switch
                                                    id={`tmc-${motor.index}-${field.key}`}
                                                    checked={draft.tmc[field.key] === true}
                                                    onCheckedChange={(checked) =>
                                                        tuningState.setTmc(motor.index, field.key, checked)}
                                            />
                                        </div>
                                    {:else}
                                        <div class="space-y-1">
                                            <Label
                                                    for={`tmc-${motor.index}-${field.key}`}
                                                    class="text-[10px] font-semibold tracking-wide text-muted-foreground"
                                            >
                                                {field.label}{field.unit ? ` (${field.unit})` : ''}
                                            </Label>
                                            <Input
                                                    id={`tmc-${motor.index}-${field.key}`}
                                                    type="number"
                                                    step={field.step ?? '1'}
                                                    value={draft.tmc[field.key]}
                                                    class="tabular-nums {tuningState.isTmcChanged(motor.index, field.key) ? 'border-primary' : ''}"
                                                    oninput={(event) => onTmcInput(motor.index, field.key, event)}
                                                    onblur={(event) => onTmcBlur(motor.index, field.key, event)}
                                            />
                                        </div>
                                    {/if}
                                {/each}

                                <div class="space-y-1">
                                    <Label class="text-[10px] font-semibold tracking-wide text-muted-foreground">
                                        Microsteps
                                    </Label>
                                    <Select.Root
                                            type="single"
                                            value={String(draft.tmc.microsteps)}
                                            onValueChange={(v) => {
                                            const val = Array.isArray(v) ? v[0] : v;
                                            tuningState.setTmc(motor.index, 'microsteps', Number(val));
                                        }}
                                    >
                                        <Select.Trigger class="w-full">
                                            <Select.Value />
                                        </Select.Trigger>
                                        <Select.Content>
                                            {#each MICROSTEP_OPTIONS as ms (ms)}
                                                <Select.Item value={String(ms)} label={String(ms)}>
                                                    {ms}
                                                </Select.Item>
                                            {/each}
                                        </Select.Content>
                                    </Select.Root>
                                </div>
                            </div>
                        </div>

                        <Separator/>

                        <div class="space-y-3">
                            <div class="flex items-center gap-2">
                                <h3 class="text-xs font-semibold tracking-wide text-muted-foreground">
                                    StallGuard
                                </h3>
                                <Badge variant="outline">firmware TODO</Badge>
                            </div>
                            <div class="grid grid-cols-2 gap-3">
                                {#each TODO_TMC_FIELDS as field (field.key)}
                                    <div class="space-y-1">
                                        <Label class="text-[10px] font-semibold tracking-wide text-muted-foreground">
                                            {field.label}
                                        </Label>
                                        <Input
                                                type="number"
                                                step={field.step ?? '1'}
                                                placeholder="—"
                                                disabled
                                                title={`TODO(firmware): ${field.todo}`}
                                        />
                                    </div>
                                {/each}
                            </div>
                        </div>

                        <details class="space-y-3">
                            <summary
                                    class="flex cursor-pointer items-center gap-2 text-xs font-semibold tracking-wide text-muted-foreground">
                                Advanced chopper
                                <Badge variant="outline">firmware TODO</Badge>
                            </summary>
                            <div class="grid grid-cols-2 gap-3 pt-3">
                                {#each ADVANCED_TMC_FIELDS as field (field.key)}
                                    {#if field.kind === 'toggle'}
                                        <div class="flex items-center justify-between gap-2 rounded-md border px-3 py-2 opacity-60">
                                            <Label class="text-xs">{field.label}</Label>
                                            <Switch disabled checked={false} title={`TODO(firmware): ${field.todo}`}/>
                                        </div>
                                    {:else}
                                        <div class="space-y-1">
                                            <Label class="text-[10px] font-semibold tracking-wide text-muted-foreground">
                                                {field.label}
                                            </Label>
                                            <Input
                                                    type="number"
                                                    step={field.step ?? '1'}
                                                    placeholder="—"
                                                    disabled
                                                    title={`TODO(firmware): ${field.todo}`}
                                            />
                                        </div>
                                    {/if}
                                {/each}
                            </div>
                        </details>
                    </CardContent>

                    <CardFooter class="gap-2">
                        <Button
                                size="sm"
                                disabled={!dirty || !deviceState.connected}
                                onclick={() => tuningState.apply(motor.index)}
                        >
                            Apply changes
                        </Button>

                        <Button
                                size="sm"
                                variant="outline"
                                disabled={!dirty}
                                onclick={() => tuningState.reset(motor.index)}
                        >
                            Revert
                        </Button>
                    </CardFooter>
                {/if}
            </Card>
        {/each}
    </div>
{/if}