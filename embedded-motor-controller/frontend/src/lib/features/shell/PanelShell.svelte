<script lang="ts">
    import { viewport } from './viewport.svelte';
    import PanelNav from './PanelNav.svelte';
    import PanelRouter from './PanelRouter.svelte';
</script>

<div class="space-y-4 md:space-y-6">
    <PanelNav desktop={viewport.desktop} />
    <PanelRouter />
</div>