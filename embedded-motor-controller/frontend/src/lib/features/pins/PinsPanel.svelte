<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';
    import { BACKEND } from '$lib/device/device.types';

    import { Card, CardContent, CardHeader, CardTitle } from '$lib/components/ui/card';
    import { Badge } from '$lib/components/ui/badge';

    const motors = $derived(deviceState.config?.motors ?? []);

    function backendLabel(code: number): string {
        return code === BACKEND.STEPDIR ? 'STEP/DIR' : 'UART';
    }
</script>

{#if motors.length === 0}
    <p class="text-sm text-muted-foreground">
        No configuration loaded.
    </p>
{:else}
    <div class="space-y-4">
        {#each motors as motor (motor.index)}
            <Card>
                <CardHeader>
                    <div class="flex items-center justify-between gap-4">
                        <CardTitle>Motor {motor.index + 1}</CardTitle>

                        <Badge variant="secondary">
                            {backendLabel(motor.pins.backend)}
                        </Badge>
                    </div>
                </CardHeader>

                <CardContent>
                    <div class="grid grid-cols-3 gap-2">
                        {#each [
                            ['TX', motor.pins.tx_gpio],
                            ['RX', motor.pins.rx_gpio],
                            ['EN', motor.pins.en_gpio],
                            ['STEP', motor.pins.step_gpio],
                            ['DIR', motor.pins.dir_gpio],
                            ['UART', motor.pins.uart_port],
                        ] as [label, value] (label)}
                            <div class="rounded-md border bg-muted/40 p-2 text-center">
                                <p class="text-[10px] font-medium tracking-wide text-muted-foreground">
                                    {label}
                                </p>

                                <p class="text-lg font-semibold tabular-nums">
                                    {value}
                                </p>
                            </div>
                        {/each}
                    </div>
                </CardContent>
            </Card>
        {/each}
    </div>
{/if}