<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';

    import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '$lib/components/ui/card';
    import { Separator } from '$lib/components/ui/separator';

    const motors = $derived(deviceState.config?.motors ?? []);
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
                    <CardTitle>Motor {motor.index + 1}</CardTitle>
                    <CardDescription>
                        {motor.tmc.microsteps} µsteps · {motor.mechanics.full_steps_per_rev} steps/rev
                    </CardDescription>
                </CardHeader>

                <CardContent class="space-y-3">
                    <dl class="grid grid-cols-[auto_1fr] gap-x-4 gap-y-1.5 text-sm">
                        <dt class="text-muted-foreground">Max speed</dt>
                        <dd class="text-right tabular-nums">{motor.limits.max_speed_usteps_s}</dd>

                        <dt class="text-muted-foreground">Accel</dt>
                        <dd class="text-right tabular-nums">{motor.limits.accel_usteps_s2}</dd>

                        <dt class="text-muted-foreground">Decel</dt>
                        <dd class="text-right tabular-nums">{motor.limits.decel_usteps_s2}</dd>
                    </dl>

                    <Separator />

                    <dl class="grid grid-cols-[auto_1fr] gap-x-4 gap-y-1.5 text-sm">
                        <dt class="text-muted-foreground">Run current</dt>
                        <dd class="text-right tabular-nums">{motor.tmc.run_current_ma} mA</dd>

                        <dt class="text-muted-foreground">Hold current</dt>
                        <dd class="text-right tabular-nums">{motor.tmc.hold_current_ma} mA</dd>
                    </dl>
                </CardContent>
            </Card>
        {/each}
    </div>
{/if}