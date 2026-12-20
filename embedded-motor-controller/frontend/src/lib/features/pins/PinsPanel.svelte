<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';

    import { Badge } from '$lib/components/ui/badge';
    import { Button } from '$lib/components/ui/button';
    import { Card, CardContent, CardDescription, CardFooter, CardHeader, CardTitle } from '$lib/components/ui/card';
    import { Input } from '$lib/components/ui/input';
    import { Label } from '$lib/components/ui/label';
    import { Separator } from '$lib/components/ui/separator';
    import * as ToggleGroup from '$lib/components/ui/toggle-group';

    import { pinsState } from './pins-state.svelte';
    import { BACKEND_OPTIONS, MECH_FIELDS, PIN_FIELDS, type PinFieldDef } from './pins.types';
    import { rebootDevice } from '$lib/device/device-runtime';

    const motors = $derived(deviceState.config?.motors ?? []);

    function backendLabel(code: number | undefined): string {
        return code === 0 ? 'STEP/DIR' : 'UART';
    }

    function pendingReboot(index: number): boolean {
        const active = deviceState.activePins[index];
        const motor = deviceState.motor(index);
        if (!active || !motor) return false;

        return JSON.stringify(active) !== JSON.stringify(motor.pins);
    }

    function onFieldInput(index: number, field: PinFieldDef, event: Event) {
        const raw = (event.currentTarget as HTMLInputElement).value;
        const parsed = Number(raw);

        if (raw !== '' && Number.isFinite(parsed)) {
            pinsState.setField(index, field.key, parsed);
        }
    }

    function onFieldBlur(index: number, field: PinFieldDef, event: Event) {
        // An emptied or half-typed field snaps back to the draft value.
        const value = pinsState.draft(index)?.[field.key];
        (event.currentTarget as HTMLInputElement).value = value === undefined ? '' : String(value);
    }

    function fieldGrid(index: number, fields: PinFieldDef[]) {
        return fields;
    }
</script>

{#if motors.length === 0}
    <p class="text-sm text-muted-foreground">
        No configuration loaded.
    </p>
{:else}
    <div class="space-y-4">
        {#each motors as motor (motor.index)}
            {@const draft = pinsState.draft(motor.index)}
            {@const dirty = pinsState.isDirty(motor.index)}
            {@const pending = pendingReboot(motor.index)}

            <Card>
                <CardHeader>
                    <div class="flex flex-wrap items-center gap-2">
                        <CardTitle>Motor {motor.index + 1}</CardTitle>

                        <span class="flex-1"></span>

                        {#if pending}
                            <Badge variant="destructive">Reboot pending</Badge>
                        {/if}

                        <Badge variant="secondary" class="font-mono">
                            {backendLabel(deviceState.activePins[motor.index]?.backend)} active
                        </Badge>
                    </div>

                    <CardDescription>
                        Edits are stored on the device and take effect after a reboot.
                    </CardDescription>
                </CardHeader>

                {#if draft}
                    <CardContent class="space-y-5">
                        <ToggleGroup.Root
                                type="single"
                                value={String(draft.backend)}
                                onValueChange={(value) => pinsState.setField(motor.index, 'backend', Number(value))}
                                aria-label={`Motor ${motor.index + 1} backend`}
                                class="gap-1 rounded-none bg-transparent p-0 shadow-none"
                        >
                            {#each BACKEND_OPTIONS as option (option.value)}
                                <ToggleGroup.Item
                                        value={String(option.value)}
                                        class="h-8 rounded-md! px-4 text-xs font-semibold
                                               data-[state=on]:bg-primary data-[state=on]:text-primary-foreground"
                                >
                                    {option.label}
                                </ToggleGroup.Item>
                            {/each}
                        </ToggleGroup.Root>

                        <Separator />

                        <div class="grid grid-cols-2 gap-3 sm:grid-cols-3">
                            {#each fieldGrid(motor.index, PIN_FIELDS) as field (field.key)}
                                <div class="space-y-1">
                                    <Label
                                            for={`pin-${motor.index}-${field.key}`}
                                            class="text-[10px] font-semibold tracking-wide text-muted-foreground"
                                    >
                                        {field.label}
                                    </Label>

                                    <Input
                                            id={`pin-${motor.index}-${field.key}`}
                                            type="number"
                                            step={field.step ?? '1'}
                                            value={draft[field.key]}
                                            class="tabular-nums {pinsState.isChanged(motor.index, field.key) ? 'border-primary' : ''}"
                                            oninput={(event) => onFieldInput(motor.index, field, event)}
                                            onblur={(event) => onFieldBlur(motor.index, field, event)}
                                    />
                                </div>
                            {/each}
                        </div>

                        <Separator />

                        <div class="grid grid-cols-2 gap-3">
                            {#each fieldGrid(motor.index, MECH_FIELDS) as field (field.key)}
                                <div class="space-y-1">
                                    <Label
                                            for={`mech-${motor.index}-${field.key}`}
                                            class="text-[10px] font-semibold tracking-wide text-muted-foreground"
                                    >
                                        {field.label}
                                    </Label>

                                    <Input
                                            id={`mech-${motor.index}-${field.key}`}
                                            type="number"
                                            step={field.step ?? '1'}
                                            value={draft[field.key]}
                                            class="tabular-nums {pinsState.isChanged(motor.index, field.key) ? 'border-primary' : ''}"
                                            oninput={(event) => onFieldInput(motor.index, field, event)}
                                            onblur={(event) => onFieldBlur(motor.index, field, event)}
                                    />
                                </div>
                            {/each}
                        </div>
                    </CardContent>

                    <CardFooter class="gap-2">
                        <Button
                                size="sm"
                                disabled={!dirty || !deviceState.connected}
                                onclick={() => pinsState.stage(motor.index)}
                        >
                            Stage changes
                        </Button>

                        <Button
                                size="sm"
                                variant="outline"
                                disabled={!dirty}
                                onclick={() => pinsState.reset(motor.index)}
                        >
                            Revert
                        </Button>
                    </CardFooter>
                {/if}
            </Card>
        {/each}

        {#if deviceState.rebootRequired}
            <Card class="border-destructive/50 bg-destructive/5">
                <CardHeader>
                    <CardTitle class="text-destructive">Reboot required</CardTitle>
                    <CardDescription>
                        Staged changes will take effect after a reboot. Motors will stop during restart.
                    </CardDescription>
                </CardHeader>
                <CardContent>
                    <Button
                            variant="destructive"
                            class="w-full"
                            onclick={() => rebootDevice()}
                            disabled={deviceState.rebooting}
                    >
                        {deviceState.rebooting ? 'Rebooting…' : 'Reboot now'}
                    </Button>
                </CardContent>
            </Card>
        {/if}
    </div>
{/if}