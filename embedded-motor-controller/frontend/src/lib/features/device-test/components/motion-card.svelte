
<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';

    import {
        Card,
        CardContent,
        CardDescription,
        CardHeader,
        CardTitle,
    } from '$lib/components/ui/card';

    import { Badge } from '$lib/components/ui/badge';
    import { Separator } from '$lib/components/ui/separator';

    const motion = $derived(deviceState.motion);

    const motionLabel = $derived.by(() => {
        if (!deviceState.connected) return 'Disconnected';

        if (motion.current === motion.target) {
            return 'At target';
        }

        return 'Moving';
    });

    const motionVariant = $derived(
        !deviceState.connected
            ? 'secondary'
            : motion.current === motion.target
                ? 'default'
                : 'outline',
    );
</script>

<Card>
    <CardHeader>
        <div class="flex items-center justify-between gap-4">
            <div class="space-y-1">
                <CardTitle>Motion</CardTitle>
                <CardDescription>
                    Live motor position and target
                </CardDescription>
            </div>

            <Badge variant={motionVariant}>
                {motionLabel}
            </Badge>
        </div>
    </CardHeader>

    <CardContent>
        {#if !deviceState.connected}
            <p class="text-sm text-muted-foreground">
                Connect to a device to monitor motion.
            </p>
        {:else}
            <div class="grid grid-cols-2 gap-4">
                <div class="space-y-1">
                    <p class="text-sm text-muted-foreground">
                        Current position
                    </p>
                    <p class="text-2xl font-semibold tabular-nums">
                        {motion.current}
                    </p>
                </div>

                <div class="space-y-1">
                    <p class="text-sm text-muted-foreground">
                        Target position
                    </p>
                    <p class="text-2xl font-semibold tabular-nums">
                        {motion.target}
                    </p>
                </div>
            </div>

            <Separator class="my-4" />

            <div class="flex items-center justify-between gap-4">
                <span class="text-sm text-muted-foreground">
                    Motion profile
                </span>
                <span class="text-sm font-medium tabular-nums">
                    {motion.profile}
                </span>
            </div>
        {/if}
    </CardContent>
</Card>
