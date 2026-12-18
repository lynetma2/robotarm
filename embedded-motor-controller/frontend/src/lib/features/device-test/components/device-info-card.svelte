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

    const info = $derived(deviceState.info);
</script>

<Card>
    <CardHeader>
        <div class="flex items-center justify-between gap-4">
            <div class="space-y-1">
                <CardTitle>Device information</CardTitle>
                <CardDescription>
                    Firmware and hardware details
                </CardDescription>
            </div>

            <Badge variant={info ? 'default' : 'secondary'}>
                {info ? 'Available' : 'Unavailable'}
            </Badge>
        </div>
    </CardHeader>

    <CardContent>
        {#if !deviceState.connected}
            <p class="text-sm text-muted-foreground">
                Connect to a device to retrieve its information.
            </p>
        {:else if deviceState.syncing}
            <p class="text-sm text-muted-foreground">
                Retrieving device information...
            </p>
        {:else if !info}
            <p class="text-sm text-muted-foreground">
                Device information is unavailable.
            </p>
        {:else}
            <div class="space-y-3">
                {#each Object.entries(info) as [key, value]}
                    <div class="flex items-start justify-between gap-4">
                        <span class="text-sm text-muted-foreground">
                            {key}
                        </span>

                        <span class="text-sm font-medium text-right break-all">
                            {value == null ? '—' : String(value)}
                        </span>
                    </div>
                {/each}
            </div>
        {/if}
    </CardContent>
</Card>