<script lang="ts">
    import { onMount } from 'svelte';

    import {
        openDevice,
        closeDevice,
    } from '$lib/device/device-runtime';

    import { createTransport } from '$lib/device/transports/create-transport';
    import { MockTransport } from '$lib/device/transports/mock-transport';

    import DevTransportPanel from '$lib/features/shell/DevTransportPanel.svelte';
    import BenchPage from './pages/BenchPage.svelte';

    const transport = createTransport();
    const mock = transport instanceof MockTransport
        ? transport
        : null;

    onMount(() => {
        openDevice(transport);

        return closeDevice;
    });
</script>

<BenchPage />

<DevTransportPanel transport={mock} />