
<script lang="ts">
    import { onMount } from 'svelte';
    import { openDevice, closeDevice } from '$lib/device/device-runtime';
    import DeviceTestPage from './lib/features/device-test/device-test-page.svelte';

    onMount(() => {
        openDevice();

        return () => {
            closeDevice();
        };
    });
</script>

<DeviceTestPage />
