<script lang="ts">
    import { onDestroy } from 'svelte';
    import { toast } from 'svelte-sonner';

    import Minus from '@lucide/svelte/icons/minus';
    import Plus from '@lucide/svelte/icons/plus';
    import RotateCcw from '@lucide/svelte/icons/rotate-ccw';
    import RotateCw from '@lucide/svelte/icons/rotate-cw';
    import Square from '@lucide/svelte/icons/square';
    import Play from '@lucide/svelte/icons/play';

    import { Badge } from '$lib/components/ui/badge';
    import { Button } from '$lib/components/ui/button';
    import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '$lib/components/ui/card';
    import { Input } from '$lib/components/ui/input';
    import { Label } from '$lib/components/ui/label';
    import { Separator } from '$lib/components/ui/separator';
    import { Slider } from '$lib/components/ui/slider';
    import * as ToggleGroup from '$lib/components/ui/toggle-group';

    import { jogState } from './jog-state.svelte';
    import { createHoldHandlers } from './hold-to-jog';
    import MotorScopeSelect from './MotorScopeSelect.svelte';
    import type { JogDirection } from './jog.types';
    import DegreeScopeSelect from "$lib/features/jog/DegreeScopeSelect.svelte";

    const ccwHold = createHoldHandlers(-1);
    const cwHold = createHoldHandlers(1);

    const latchItemClass =
        'h-16 flex-1 rounded-md! border border-input text-base font-semibold ' +
        'data-[state=on]:border-primary data-[state=on]:bg-primary data-[state=on]:text-primary-foreground';

    let editing = $state(false);
    let draft = $state('');

    const display = $derived(editing ? draft : jogState.rps.toFixed(2));

    const latchValue = $derived(jogState.latched ? String(jogState.latched) : '');

    const modeLabel = $derived.by(() => {
        if (!jogState.canJog) return 'Unavailable';
        if (jogState.momentary) return jogState.momentary > 0 ? 'Jog CW' : 'Jog CCW';
        if (jogState.latched) return jogState.latched > 0 ? 'Latched CW' : 'Latched CCW';
        return 'Idle';
    });

    function onInput(event: Event) {
        draft = (event.currentTarget as HTMLInputElement).value;

        const parsed = Number(draft);
        if (draft !== '' && Number.isFinite(parsed)) {
            jogState.setRps(parsed);
        }
    }

    function commit() {
        editing = false;
        draft = jogState.rps.toFixed(2);
    }

    function onSlider(value: number | number[]) {
        jogState.setRps(Array.isArray(value) ? value[0] : value);
    }

    function onLatchChange(value: string) {
        jogState.setLatch(value ? (Number(value) as JogDirection) : 0);
    }

    function stopEverything() {
        jogState.stopAll();
        toast.warning('All motion stopped');
    }

    function onDegreeValueChange(event: any) {
        const raw = event.currentTarget.value;
        if (raw === '') return;

        const value = Number(raw);
        if (!Number.isFinite(value)) return;

        if (jogState.degreeMode === 'moveTo') {
            jogState.setMoveTo(value);
        } else {
            jogState.setMoveAmount(value);
        }
    }

    function startDegreeRun() {

    }

    function stopDegreeRun() {

    }

    const onWindowBlur = () => jogState.stopAll();

    const onVisibility = () => {
        if (document.hidden) jogState.stopAll();
    };

    const onKey = (event: KeyboardEvent) => {
        if (event.key === 'Escape') stopEverything();
    };

    window.addEventListener('blur', onWindowBlur);
    document.addEventListener('visibilitychange', onVisibility);
    window.addEventListener('keydown', onKey);

    onDestroy(() => {
        window.removeEventListener('blur', onWindowBlur);
        document.removeEventListener('visibilitychange', onVisibility);
        window.removeEventListener('keydown', onKey);

        jogState.end();
    });
</script>

<div class="space-y-4">
    <Card>
        <CardHeader>
            <div class="flex items-start justify-between gap-3">
                <div class="space-y-1">
                    <CardTitle>Speed</CardTitle>
                    <CardDescription>
                        Limit {jogState.maxRps.toFixed(2)} RPS
                    </CardDescription>
                </div>

                <Badge variant="outline" class="font-mono">
                    {jogState.backendLabel}
                </Badge>
            </div>
        </CardHeader>

        <CardContent class="space-y-5">
            <MotorScopeSelect />

            <div class="flex flex-wrap items-end justify-between gap-4">
                <div class="space-y-1.5">
                    <Label for="jog-speed">Commanded</Label>

                    <div class="flex items-center gap-2">
                        <Button
                                variant="outline"
                                size="icon"
                                aria-label="Decrease by 0.01 RPS"
                                onclick={() => jogState.nudge(-0.01)}
                        >
                            <Minus class="size-4" />
                        </Button>

                        <Input
                                id="jog-speed"
                                type="number"
                                inputmode="decimal"
                                step="0.01"
                                min="0"
                                max={jogState.maxRps}
                                value={display}
                                class="h-12 w-28 text-center text-2xl font-semibold tabular-nums"
                                onfocus={() => {
                                    editing = true;
                                    draft = jogState.rps.toFixed(2);
                                }}
                                oninput={onInput}
                                onblur={commit}
                                onkeydown={(event) => {
                                    if (event.key === 'Enter') event.currentTarget.blur();
                                }}
                        />

                        <Button
                                variant="outline"
                                size="icon"
                                aria-label="Increase by 0.01 RPS"
                                onclick={() => jogState.nudge(0.01)}
                        >
                            <Plus class="size-4" />
                        </Button>

                        <span class="text-xs font-semibold tracking-wide text-muted-foreground">
                            RPS
                        </span>
                    </div>
                </div>

                <div class="text-right text-xs tabular-nums text-muted-foreground">
                    <div>
                        <span class="font-semibold text-foreground">{jogState.speedUsteps}</span> µsteps/s
                    </div>

                    {#if jogState.scope === 'both'}
                        <div>{jogState.rpmFor(0).toFixed(0)} / {jogState.rpmFor(1).toFixed(0)} RPM</div>
                    {:else}
                        <div>{jogState.rpmFor(jogState.primaryId).toFixed(0)} RPM</div>
                    {/if}
                </div>
            </div>

            <Slider
                    type="single"
                    value={jogState.rps}
                    onValueChange={onSlider}
                    min={0}
                    max={Math.max(0.1, jogState.maxRps)}
                    step={0.01}
                    aria-label="Speed in revolutions per second"
                    class="jog-slider"
            />

            <Separator />

            <div class="flex items-center justify-between gap-3">
                <span class="text-sm text-muted-foreground">State</span>

                <Badge variant={jogState.jogMode === 'idle' ? 'secondary' : 'default'}>
                    {modeLabel}
                </Badge>
            </div>
        </CardContent>
    </Card>

    <Card>
        <CardHeader>
            <CardTitle>Jog</CardTitle>
            <CardDescription>Hold to move, release to stop.</CardDescription>
        </CardHeader>

        <CardContent>
            <div class="grid grid-cols-2 gap-3">
                <Button
                        {...ccwHold}
                        variant={jogState.momentary === -1 ? 'default' : 'outline'}
                        disabled={!jogState.canJog}
                        aria-pressed={jogState.momentary === -1}
                        class="h-16 touch-none text-base font-semibold select-none"
                >
                    <RotateCcw class="size-5" />
                    CCW
                </Button>

                <Button
                        {...cwHold}
                        variant={jogState.momentary === 1 ? 'default' : 'outline'}
                        disabled={!jogState.canJog}
                        aria-pressed={jogState.momentary === 1}
                        class="h-16 touch-none text-base font-semibold select-none"
                >
                    CW
                    <RotateCw class="size-5" />
                </Button>
            </div>
        </CardContent>
    </Card>

    <Card>
        <CardHeader>
            <CardTitle>Keep running</CardTitle>
            <CardDescription>
                Runs until stopped. The link dropping still stops the motor.
            </CardDescription>
        </CardHeader>

        <CardContent class="space-y-3">
            <ToggleGroup.Root
                    type="single"
                    value={latchValue}
                    onValueChange={onLatchChange}
                    disabled={!jogState.canJog}
                    aria-label="Latched direction"
                    class="w-full gap-3 rounded-none bg-transparent p-0 shadow-none"
            >
                <ToggleGroup.Item value="-1" class={latchItemClass}>
                    <RotateCcw class="size-5" />
                    CCW
                </ToggleGroup.Item>

                <ToggleGroup.Item value="1" class={latchItemClass}>
                    CW
                    <RotateCw class="size-5" />
                </ToggleGroup.Item>
            </ToggleGroup.Root>

            <Button
                    class="h-12 w-full bg-destructive text-white text-sm font-bold tracking-widest hover:bg-destructive/90"
                    onclick={stopEverything}
            >
                <Square class="size-3.5 fill-current" />
                STOP
            </Button>
        </CardContent>
    </Card>

    <Card>
        <CardHeader>
            <CardTitle>Move degrees</CardTitle>
            <CardDescription>
                Runs until the amount of degrees has ben moved.
            </CardDescription>
        </CardHeader>

        <CardContent class="space-y-3">
            <DegreeScopeSelect />

            <Input
                    id={`degree-input`}
                    type="number"
                    step={'1'}
                    min={jogState.degreeMode === 'moveAmount' ? 1 : undefined}
                    value={jogState.degreeValue}
                    oninput={onDegreeValueChange}
            />

            <Button
                    class="h-12 w-full"
                    disabled={!jogState.canJog || jogState.degreeRunning}
                    onclick={startDegreeRun}
            >
                <Play class="size-3.5 fill-current" />
                RUN
            </Button>

            <Button
                    class="h-12 w-full bg-destructive text-white text-sm font-bold tracking-widest hover:bg-destructive/90"
                    disabled={!jogState.degreeRunning}
                    onclick={stopDegreeRun}
            >
                <Square class="size-3.5 fill-current" />
                STOP
            </Button>
        </CardContent>
    </Card>
</div>