
<script lang="ts">
    import ConnectionCard from './components/connection-card.svelte';
    import DeviceInfoCard from './components/device-info-card.svelte';
    import MotionCard from './components/motion-card.svelte';
    import TrafficCard from './components/traffic-card.svelte';
</script>

<svelte:head>
    <title>Device Test</title>
    <meta
            name="description"
            content="Device connection and information test page"
    />
</svelte:head>

<main class="container mx-auto max-w-3xl space-y-6 p-6">
    <header class="space-y-1">
        <h1 class="text-2xl font-semibold tracking-tight">
            Device Test
        </h1>
        <p class="text-sm text-muted-foreground">
            Test the connection and inspect device information.
        </p>
    </header>

    <section class="space-y-4">
        <ConnectionCard />
        <DeviceInfoCard />
        <MotionCard />
        <TrafficCard />
    </section>
</main>
