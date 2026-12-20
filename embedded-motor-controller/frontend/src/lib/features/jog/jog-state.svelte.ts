import { deviceState } from '$lib/device/device-state.svelte';
import { deviceService } from '$lib/device/device-runtime';
import { BACKEND, type MotorConfig } from '$lib/device/device.types';

import {
    PROFILE_BY_SCOPE,
    SCOPE_BY_PROFILE,
    type JogDirection,
    type JogMode,
    type ScopeKey, type DegreeScopeKey,
} from './jog.types';

function ustepsPerRev(motor: MotorConfig | null): number {
    if (!motor) return 16 * 200;

    return (
        motor.tmc.microsteps *
        motor.mechanics.full_steps_per_rev *
        motor.mechanics.gear_ratio
    );
}

class JogState {
    /** Raw requested speed; clamped against the live limit on read. */
    speedRps = $state(2);

    momentary = $state<JogDirection | 0>(0);
    latched = $state<JogDirection | 0>(0);

    readonly scope = $derived(
        SCOPE_BY_PROFILE[deviceState.motion.profile] ?? 'm1',
    );

    readonly motorIds = $derived(
        this.scope === 'both' ? [0, 1] : [this.scope === 'm2' ? 1 : 0],
    );

    readonly primaryId = $derived(this.motorIds[0]);

    readonly divisor = $derived(
        ustepsPerRev(deviceState.motor(this.primaryId)),
    );

    /** BOTH is capped by the most restrictive motor. */
    readonly maxUsteps = $derived.by(() => {
        const limits = this.motorIds
            .map((id) => deviceState.motor(id)?.limits.max_speed_usteps_s)
            .filter((value): value is number => typeof value === 'number');

        return limits.length ? Math.min(...limits) : deviceState.maxSpeedUsteps;
    });

    readonly maxRps = $derived(this.maxUsteps / this.divisor);

    readonly rps = $derived(Math.min(this.speedRps, this.maxRps));

    readonly speedUsteps = $derived(Math.round(this.rps * this.divisor));

    readonly mode = $derived<JogMode>(
        this.momentary ? 'momentary' : this.latched ? 'latched' : 'idle',
    );

    readonly canJog = $derived(
        deviceState.connected && deviceState.ready && !deviceState.rebooting,
    );

    readonly backendLabel = $derived.by(() => {
        const codes = this.motorIds.map(
            (id) => deviceState.motor(id)?.pins.backend,
        );

        if (codes.some((code) => code === undefined)) return '—';
        if (codes.every((code) => code === codes[0])) {
            return codes[0] === BACKEND.STEPDIR ? 'STEP/DIR' : 'UART';
        }

        return 'MIXED';
    });

    rpmFor(id: number): number {
        return (this.speedUsteps / ustepsPerRev(deviceState.motor(id))) * 60;
    }

    setRps(value: number): void {
        if (!Number.isFinite(value)) return;

        this.speedRps = Math.max(0, Math.min(value, this.maxRps));

        if (this.mode !== 'idle') {
            deviceService().setJogSpeed(this.speedUsteps);
        }
    }

    nudge(delta: number): void {
        this.setRps(this.rps + delta);
    }

    setScope(key: ScopeKey): void {
        if (!deviceState.connected) return;

        this.stopAll();
        deviceService().setProfile(key as never);
    }

    begin(direction: JogDirection): void {
        if (!this.canJog) return;

        this.latched = 0;
        this.momentary = direction;

        deviceService().startJog(direction, this.speedUsteps);
    }

    end(): void {
        if (!this.momentary) return;

        this.momentary = 0;

        if (!this.latched && deviceState.connected) {
            deviceService().stopJog();
        }
    }

    setLatch(direction: JogDirection | 0): void {
        if (!this.canJog) return;

        this.momentary = 0;
        this.latched = direction;

        if (direction) {
            deviceService().startJog(direction, this.speedUsteps);
        } else {
            deviceService().stopJog();
        }
    }

    stopAll(): void {
        const wasMoving = this.mode !== 'idle';

        this.momentary = 0;
        this.latched = 0;

        if (wasMoving && deviceState.connected) {
            deviceService().stopJog();
        }
    }
}

export const jogState = new JogState();