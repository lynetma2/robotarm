<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';

    import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '$lib/components/ui/card';
    import { Badge } from '$lib/components/ui/badge';

    const motion = $derived(deviceState.motion);

    const profileName = $derived(
        ['M1', 'M2', 'BOTH'][motion.profile] ?? `#${motion.profile}`,
    );

    const stateLabel = $derived.by(() => {
        if (!deviceState.connected) return 'Disconnected';
        if (motion.current === 0 && motion.target === 0) return 'Idle';
        if (motion.current === motion.target) return 'At speed';
        return 'Ramping';
    });
</script>

<Card>
    <CardHeader>
        <div class="flex items-start justify-between gap-4">
            <div class="space-y-1">
                <CardTitle>Speed</CardTitle>
                <CardDescription>Live ramped velocity</CardDescription>
            </div>

            <Badge variant={deviceState.connected ? 'default' : 'secondary'}>
                {stateLabel}
            </Badge>
        </div>
    </CardHeader>

    <CardContent class="space-y-4">
        <div class="grid grid-cols-2 gap-4">
            <div class="space-y-1">
                <p class="text-sm text-muted-foreground">Current</p>
                <p class="text-2xl font-semibold tabular-nums">{motion.current}</p>
                <p class="text-xs text-muted-foreground">µsteps/s</p>
            </div>

            <div class="space-y-1">
                <p class="text-sm text-muted-foreground">Target</p>
                <p class="text-2xl font-semibold tabular-nums">{motion.target}</p>
                <p class="text-xs text-muted-foreground">µsteps/s</p>
            </div>
        </div>

        <div class="flex items-center justify-between">
            <span class="text-sm text-muted-foreground">Profile</span>
            <span class="text-sm font-medium">{profileName}</span>
        </div>
    </CardContent>
</Card>