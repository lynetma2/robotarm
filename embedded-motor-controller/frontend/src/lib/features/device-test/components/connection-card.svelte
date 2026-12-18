
<script lang="ts">
    import { deviceState } from '$lib/device/device-state.svelte';
    import { openDevice, closeDevice } from '$lib/device/device-runtime';

    import { Badge } from '$lib/components/ui/badge';
    import { Button } from '$lib/components/ui/button';
    import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '$lib/components/ui/card';
    import { Separator } from '$lib/components/ui/separator';

    let reconnecting = $state(false);

    const connectionLabel = $derived.by(() => {
        if (deviceState.status === 'open') return 'Connected';
        if (deviceState.status === 'connecting') return 'Connecting';
        if (deviceState.status === 'error') return 'Connection error';
        if (deviceState.status === 'closed') return 'Disconnected';

        return 'Idle';
    });

    const connectionVariant = $derived.by(() => {
        if (deviceState.status === 'open') return 'default';
        if (deviceState.status === 'error') return 'destructive';

        return 'secondary';
    });

    const syncLabel = $derived.by(() => {
        if (!deviceState.connected) return 'Not connected';
        if (deviceState.syncing) return 'Synchronizing';
        if (deviceState.ready) return 'Ready';

        return 'Not synchronized';
    });

    const syncVariant = $derived.by(() => {
        if (deviceState.ready) return 'default';
        if (deviceState.syncing) return 'secondary';

        return 'outline';
    });

    function reconnect() {
        if (reconnecting) return;

        reconnecting = true;

        closeDevice();
        openDevice();

        reconnecting = false;
    }
</script>

<Card>
    <CardHeader>
        <div class="flex items-start justify-between gap-4">
            <div class="space-y-1">
                <CardTitle>Device connection</CardTitle>
                <CardDescription>
                    WebSocket connection and device synchronization
                </CardDescription>
            </div>

            <Badge variant={connectionVariant}>
                {connectionLabel}
            </Badge>
        </div>
    </CardHeader>

    <CardContent class="space-y-4">
        <div class="flex items-center justify-between">
            <span class="text-sm text-muted-foreground">
                Synchronization
            </span>

            <Badge variant={syncVariant}>
                {syncLabel}
            </Badge>
        </div>

        <Separator />

        {#if deviceState.lastError}
            <div class="rounded-md border border-destructive/30 bg-destructive/5 p-3">
                <p class="text-sm font-medium text-destructive">
                    Device error
                </p>
                <p class="mt-1 text-sm text-muted-foreground break-words">
                    {deviceState.lastError}
                </p>
            </div>
        {/if}

        <div class="flex justify-end">
            <Button
                    variant="outline"
                    onclick={reconnect}
                    disabled={reconnecting || deviceState.status === 'connecting'}
            >
                {reconnecting ? 'Reconnecting…' : 'Reconnect'}
            </Button>
        </div>
    </CardContent>
</Card>
