<script lang="ts">
    import { onDestroy } from 'svelte';
    import { toast } from 'svelte-sonner';

    import Minus from '@lucide/svelte/icons/minus';
    import Plus from '@lucide/svelte/icons/plus';
    import RotateCcw from '@lucide/svelte/icons/rotate-ccw';
    import RotateCw from '@lucide/svelte/icons/rotate-cw';
    import Square from '@lucide/svelte/icons/square';
    import Play from '@lucide/svelte/icons/play';

    import { deviceState } from '$lib/device/device-state.svelte';

    import { Badge } from '$lib/components/ui/badge';
    import { Button } from '$lib/components/ui/button';
    import {
        Card,
        CardContent,
        CardDescription,
        CardHeader,
        CardTitle,
    } from '$lib/components/ui/card';
    import { Input } from '$lib/components/ui/input';
    import { Label } from '$lib/components/ui/label';
    import { Separator } from '$lib/components/ui/separator';
    import { Slider } from '$lib/components/ui/slider';
    import * as ToggleGroup from '$lib/components/ui/toggle-group';

    import { motionState } from './motion-state.svelte';
    import { createHoldHandlers } from './hold-to-jog';
    import MotorScopeSelect from './MotorScopeSelect.svelte';
    import DegreeModeSelect from './DegreeModeSelect.svelte';

    import type { JogDirection } from './motion.types';

    const ccwHold = createHoldHandlers(-1);
    const cwHold = createHoldHandlers(1);

    const latchItemClass =
        'h-16 flex-1 rounded-md! border border-input text-base font-semibold ' +
        'data-[state=on]:border-primary data-[state=on]:bg-primary ' +
        'data-[state=on]:text-primary-foreground';

    let editing = $state(false);
    let draft = $state('');

    const display = $derived(
        editing ? draft : motionState.degreesPerSecond.toFixed(2),
    );

    const latchValue = $derived(
        motionState.isContinuous && motionState.motion.type === 'jog'
            ? String(motionState.motion.direction)
            : '',
    );

    // Keep the UI's degree-move state synchronized with actual feedback.
    $effect(() => {
        deviceState.motion;
        motionState.syncFeedback();
    });

    function onInput(event: Event) {
        draft = (event.currentTarget as HTMLInputElement).value;

        const parsed = Number(draft);

        if (draft !== '' && Number.isFinite(parsed)) {
            motionState.setSpeed(parsed);
        }
    }

    function commit() {
        editing = false;
        draft = motionState.degreesPerSecond.toFixed(2);
    }

    function onSlider(value: number | number[]) {
        motionState.setSpeed(
            Array.isArray(value) ? value[0] : value,
        );
    }

    function onLatchChange(value: string) {
        motionState.setContinuousJog(
            value ? Number(value) as JogDirection : 0,
        );
    }

    function stopEverything() {
        motionState.stop();
        toast.warning('All motion stopped');
    }

    function startDegreeRun() {
        motionState.runDegreeMove();
    }

    const onWindowBlur = () => motionState.stop();

    const onVisibility = () => {
        if (document.hidden) {
            motionState.stop();
        }
    };

    const onKey = (event: KeyboardEvent) => {
        if (event.key === 'Escape') {
            stopEverything();
        }
    };

    const onPointerUp = () => motionState.endJog();

    window.addEventListener('blur', onWindowBlur);
    window.addEventListener('keydown', onKey);
    window.addEventListener('pointerup', onPointerUp);
    window.addEventListener('pointercancel', onPointerUp);

    document.addEventListener('visibilitychange', onVisibility);

    onDestroy(() => {
        window.removeEventListener('blur', onWindowBlur);
        window.removeEventListener('keydown', onKey);
        window.removeEventListener('pointerup', onPointerUp);
        window.removeEventListener('pointercancel', onPointerUp);

        document.removeEventListener('visibilitychange', onVisibility);

        // Deliberately do not stop motion here.
        // MotionService owns the jog heartbeat independently of this panel.
    });
</script>

<div class="space-y-4">

    <!-- Speed -->

    <Card>
        <CardHeader>
            <div class="flex items-start justify-between gap-3">
                <div class="space-y-1">
                    <CardTitle>Speed</CardTitle>
                    <CardDescription>
                        Limit {motionState.maxDegreesPerSecond.toFixed(0)} °/s
                    </CardDescription>
                </div>

                <Badge variant="outline" class="font-mono">
                    {motionState.backendLabel}
                </Badge>
            </div>
        </CardHeader>

        <CardContent class="space-y-5">
            <MotorScopeSelect />

            <div class="flex flex-wrap items-end justify-between gap-4">
                <div class="space-y-1.5">
                    <Label for="motion-speed">Configured max speed</Label>

                    <div class="flex items-center gap-2">
                        <Button
                                variant="outline"
                                size="icon"
                                aria-label="Decrease by 1 degree per second"
                                disabled={motionState.isMoving}
                                onclick={() => motionState.nudgeSpeed(-1)}
                        >
                            <Minus class="size-4" />
                        </Button>

                        <Input
                                id="motion-speed"
                                type="number"
                                inputmode="decimal"
                                step="1"
                                min="0"
                                max={motionState.maxDegreesPerSecond}
                                value={display}
                                class="h-12 w-28 text-center text-2xl font-semibold tabular-nums"
                                onfocus={() => {
                                editing = true;
                                draft = motionState.degreesPerSecond.toFixed(2);
                            }}
                                oninput={onInput}
                                onblur={commit}
                                onkeydown={(event) => {
                                if (event.key === 'Enter') {
                                    event.currentTarget.blur();
                                }
                            }}
                        />

                        <Button
                                variant="outline"
                                size="icon"
                                aria-label="Increase by 1 degree per second"
                                disabled={motionState.isMoving}
                                onclick={() => motionState.nudgeSpeed(1)}
                        >
                            <Plus class="size-4" />
                        </Button>

                        <span class="text-xs font-semibold tracking-wide text-muted-foreground">
                            °/s
                        </span>
                    </div>
                </div>
            </div>

            <Slider
                    type="single"
                    value={motionState.degreesPerSecond}
                    onValueChange={onSlider}
                    min={0}
                    max={Math.max(1, motionState.maxDegreesPerSecond)}
                    step={1}
                    disabled={motionState.isMoving}
                    aria-label="Maximum speed in degrees per second"
                    class="jog-slider"
            />

            <Separator />

            <div class="flex items-center justify-between gap-3">
                <span class="text-sm text-muted-foreground">State</span>

                <Badge variant={motionState.isMoving ? 'default' : 'secondary'}>
                    {motionState.modeLabel}
                </Badge>
            </div>
        </CardContent>
    </Card>

    <!-- Position -->

    <Card>
        <CardHeader>
            <CardTitle>Position</CardTitle>
            <CardDescription>
                Current motor angle
            </CardDescription>
        </CardHeader>

        <CardContent class="space-y-3">
            {#if motionState.scope === 'both'}
                <div class="grid grid-cols-2 gap-3">
                    <div class="rounded-md border p-3 text-center">
                        <div class="text-xs text-muted-foreground">M1</div>
                        <div class="text-2xl font-semibold tabular-nums">
                            {motionState.position.m1.toFixed(2)}°
                        </div>
                    </div>

                    <div class="rounded-md border p-3 text-center">
                        <div class="text-xs text-muted-foreground">M2</div>
                        <div class="text-2xl font-semibold tabular-nums">
                            {motionState.position.m2.toFixed(2)}°
                        </div>
                    </div>
                </div>
            {:else}
                <div class="rounded-md border p-3 text-center">
                    <div class="text-xs text-muted-foreground">
                        {motionState.scope === 'm1' ? 'M1' : 'M2'}
                    </div>

                    <div class="text-3xl font-semibold tabular-nums">
                        {motionState.primaryPosition.toFixed(2)}°
                    </div>
                </div>
            {/if}

            <Button
                    variant="outline"
                    class="w-full"
                    disabled={!motionState.canMove || motionState.isMoving}
                    onclick={() => motionState.setZero()}
            >
                Set zero position
            </Button>
        </CardContent>
    </Card>

    <!-- Momentary jog -->

    <Card>
        <CardHeader>
            <CardTitle>Jog</CardTitle>
            <CardDescription>
                Hold to move, release to stop.
            </CardDescription>
        </CardHeader>

        <CardContent>
            <div class="grid grid-cols-2 gap-3">
                <Button
                        {...ccwHold}
                        variant={
                        motionState.isMomentary &&
                        motionState.motion.type === 'jog' &&
                        motionState.motion.direction === -1
                            ? 'default'
                            : 'outline'
                    }
                        disabled={!motionState.canMove || motionState.isDegreeMoving}
                        aria-pressed={
                        motionState.isMomentary &&
                        motionState.motion.type === 'jog' &&
                        motionState.motion.direction === -1
                    }
                        class="h-16 touch-none text-base font-semibold select-none"
                >
                    <RotateCcw class="size-5" />
                    CCW
                </Button>

                <Button
                        {...cwHold}
                        variant={
                        motionState.isMomentary &&
                        motionState.motion.type === 'jog' &&
                        motionState.motion.direction === 1
                            ? 'default'
                            : 'outline'
                    }
                        disabled={!motionState.canMove || motionState.isDegreeMoving}
                        aria-pressed={
                        motionState.isMomentary &&
                        motionState.motion.type === 'jog' &&
                        motionState.motion.direction === 1
                    }
                        class="h-16 touch-none text-base font-semibold select-none"
                >
                    CW
                    <RotateCw class="size-5" />
                </Button>
            </div>
        </CardContent>
    </Card>

    <!-- Continuous jog -->

    <Card>
        <CardHeader>
            <CardTitle>Keep running</CardTitle>
            <CardDescription>
                Runs until stopped. The connection heartbeat keeps motion alive.
            </CardDescription>
        </CardHeader>

        <CardContent class="space-y-3">
            <ToggleGroup.Root
                    type="single"
                    value={latchValue}
                    onValueChange={onLatchChange}
                    disabled={!motionState.canMove || motionState.isDegreeMoving}
                    aria-label="Continuous jog direction"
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
        </CardContent>
    </Card>

    <!-- Degree movement -->

    <Card>
        <CardHeader>
            <CardTitle>Move degrees</CardTitle>
            <CardDescription>
                Move to an angle or move by a relative amount.
            </CardDescription>
        </CardHeader>

        <CardContent class="space-y-3">
            <DegreeModeSelect />

            <div class="space-y-1.5">
                <Label for="degree-input">
                    {motionState.degree.mode === 'moveTo'
                        ? 'Target angle'
                        : 'Movement amount'}
                </Label>

                <div class="flex items-center gap-2">
                    <Input
                            id="degree-input"
                            type="number"
                            step="1"
                            min={motionState.degree.mode === 'moveAmount' ? 1 : undefined}
                            value={motionState.degreeValue}
                            disabled={motionState.isMoving}
                            oninput={(event) => {
                            const value = Number(event.currentTarget.value);

                            if (event.currentTarget.value === '') return;
                            if (!Number.isFinite(value)) return;

                            if (motionState.degree.mode === 'moveTo') {
                                motionState.setMoveTo(value);
                            } else {
                                motionState.setMoveAmount(value);
                            }
                        }}
                    />

                    <span class="text-sm text-muted-foreground">°</span>
                </div>
            </div>

            <Button
                    class="h-12 w-full"
                    disabled={!motionState.canMove || motionState.isMoving}
                    onclick={startDegreeRun}
            >
                <Play class="size-3.5 fill-current" />
                RUN
            </Button>
        </CardContent>
    </Card>

    <!-- Global STOP -->

    <Button
            class="h-12 w-full bg-destructive text-white text-sm font-bold tracking-widest hover:bg-destructive/90"
            disabled={!motionState.isMoving}
            onclick={stopEverything}
    >
        <Square class="size-3.5 fill-current" />
        STOP ALL MOTION
    </Button>

</div>