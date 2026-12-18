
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
    import { Button } from '$lib/components/ui/button';
    import { Separator } from '$lib/components/ui/separator';

    const traffic = $derived(deviceState.traffic);

    const outgoingCount = $derived(
        traffic.filter((line) => line.direction === 'out').length,
    );

    const incomingCount = $derived(
        traffic.filter((line) => line.direction === 'in').length,
    );

    function formatTimestamp(timestamp: number): string {
        return new Date(timestamp).toLocaleTimeString();
    }
</script>

<Card>
    <CardHeader>
        <div class="flex items-start justify-between gap-4">
            <div class="space-y-1">
                <CardTitle>WebSocket traffic</CardTitle>
                <CardDescription>
                    Incoming and outgoing device messages
                </CardDescription>
            </div>

            <Button
                    variant="outline"
                    size="sm"
                    onclick={() => deviceState.clearTraffic()}
                    disabled={traffic.length === 0}
            >
                Clear
            </Button>
        </div>
    </CardHeader>

    <CardContent class="space-y-4">
        <div class="flex flex-wrap gap-2">
            <Badge variant="secondary">
                {traffic.length} messages
            </Badge>

            <Badge variant="outline">
                ↑ {outgoingCount} sent
            </Badge>

            <Badge variant="outline">
                ↓ {incomingCount} received
            </Badge>
        </div>

        <Separator />

        <div class="h-80 overflow-y-auto rounded-md border">
            {#if traffic.length === 0}
                <div class="flex h-full items-center justify-center p-6">
                    <p class="text-sm text-muted-foreground">
                        No traffic recorded yet.
                    </p>
                </div>
            {:else}
                <div class="divide-y">
                    {#each traffic as line, index (line.at + '-' + index)}
                        <div class="flex gap-3 p-3">
                            <div class="shrink-0">
                                <Badge
                                        variant={line.direction === 'out'
                                        ? 'secondary'
                                        : 'default'}
                                >
                                    {line.direction === 'out' ? 'OUT' : 'IN'}
                                </Badge>
                            </div>

                            <div class="min-w-0 flex-1 space-y-1">
                                <p class="text-xs text-muted-foreground">
                                    {formatTimestamp(line.at)}
                                </p>

                                <pre class="whitespace-pre-wrap break-all font-mono text-xs">{line.text}</pre>
                            </div>
                        </div>
                    {/each}
                </div>
            {/if}
        </div>
    </CardContent>
</Card>
