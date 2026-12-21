
import { deviceState } from '$lib/device/device-state.svelte';
import { deviceService } from '$lib/device/device-runtime';

import {
    PROFILE_BY_SCOPE,
    SCOPE_BY_PROFILE,
    type DegreeMode,
    type DegreeSettings,
    type JogDirection,
    type JogMode,
    type MotionState,
    type ScopeKey,
    type SpeedSettings,
} from './motion.types';

class MotionController {
    // Configuration

    scope = $state<ScopeKey>('m1');

    speed = $state<SpeedSettings>({
        m1: 360,
        m2: 360,
        both: 360,
    });

    degree = $state<DegreeSettings>({
        mode: 'moveAmount',
        moveTo: 0,
        moveAmount: 90,
    });

    // Active motion

    motion = $state<MotionState>({
        type: 'idle',
    });

    // Derived properties

    get motorIds(): number[] {
        return this.scope === 'both'
            ? [0, 1]
            : [this.scope === 'm2' ? 1 : 0];
    }

    get primaryId(): number {
        return this.motorIds[0];
    }

    get degreesPerSecond(): number {
        return Math.min(
            this.speed[this.scope],
            this.maxDegreesPerSecond,
        );
    }

    get maxDegreesPerSecond(): number {
        const limits = this.motorIds.map(
            (id) => deviceState.motor(id)?.limits.max_speed_degrees_s,
        );

        if (limits.some((value) => typeof value !== 'number')) {
            return 0;
        }

        return Math.min(...limits as number[]);
    }

    get isMoving(): boolean {
        return this.motion.type !== 'idle';
    }

    get isJogging(): boolean {
        return this.motion.type === 'jog';
    }

    get isDegreeMoving(): boolean {
        return this.motion.type === 'degree';
    }

    get isMomentary(): boolean {
        return (
            this.motion.type === 'jog' &&
            this.motion.mode === 'momentary'
        );
    }

    get isContinuous(): boolean {
        return (
            this.motion.type === 'jog' &&
            this.motion.mode === 'continuous'
        );
    }

    get canMove(): boolean {
        return (
            deviceState.connected &&
            deviceState.ready &&
            !deviceState.rebooting
        );
    }

    get degreeValue(): number {
        return this.degree.mode === 'moveTo'
            ? this.degree.moveTo
            : this.degree.moveAmount;
    }

    get modeLabel(): string {
        if (!this.canMove) return 'Unavailable';

        if (this.motion.type === 'idle') return 'Idle';

        if (this.motion.type === 'degree') {
            return this.motion.mode === 'moveTo'
                ? 'Moving to position'
                : 'Moving by amount';
        }

        if (this.motion.mode === 'momentary') {
            return this.motion.direction > 0
                ? 'Jog CW'
                : 'Jog CCW';
        }

        return this.motion.direction > 0
            ? 'Continuous CW'
            : 'Continuous CCW';
    }

    get backendLabel(): string {
        const codes = this.motorIds.map(
            (id) => deviceState.motor(id)?.pins.backend,
        );

        if (codes.some((code) => code === undefined)) {
            return '—';
        }

        if (!codes.every((code) => code === codes[0])) {
            return 'MIXED';
        }

        return codes[0] === 1 ? 'STEP/DIR' : 'UART';
    }

    // Configuration actions

    setScope(scope: ScopeKey): void {
        if (!deviceState.connected || this.isMoving) return;

        deviceService().setProfile(
            PROFILE_BY_SCOPE[scope],
        );

        this.scope = scope;
    }

    setSpeed(value: number): void {
        if (!Number.isFinite(value)) return;

        this.speed[this.scope] = Math.max(
            0,
            Math.min(value, this.maxDegreesPerSecond),
        );

        if (this.isJogging) {
            deviceService().setJogSpeed(
                this.degreesPerSecond,
            );
        }
    }

    nudgeSpeed(delta: number): void {
        this.setSpeed(this.degreesPerSecond + delta);
    }

    setDegreeMode(mode: DegreeMode): void {
        this.degree.mode = mode;
    }

    setMoveAmount(value: number): void {
        if (!Number.isFinite(value) || value <= 0) return;

        this.degree.moveAmount = value;
    }

    setMoveTo(value: number): void {
        if (!Number.isFinite(value)) return;

        this.degree.moveTo = value;
    }

    // Jog actions

    beginJog(direction: JogDirection): void {
        if (!this.canMove) return;

        this.stop();

        this.motion = {
            type: 'jog',
            direction,
            mode: 'momentary',
        };

        deviceService().startJog(
            direction,
            this.degreesPerSecond,
        );
    }

    endJog(): void {
        if (!this.isMomentary) return;

        this.stop();
    }

    setContinuousJog(direction: JogDirection | 0): void {
        if (!this.canMove) return;

        this.stop();

        if (!direction) return;

        this.motion = {
            type: 'jog',
            direction,
            mode: 'continuous',
        };

        deviceService().startJog(
            direction,
            this.degreesPerSecond,
        );
    }

    // Degree movement

    runDegreeMove(): void {
        if (!this.canMove || this.isMoving) return;

        const target = this.degreeValue;

        if (
            this.degree.mode === 'moveAmount' &&
            target <= 0
        ) {
            return;
        }

        this.motion = {
            type: 'degree',
            mode: this.degree.mode,
            target,
        };

        deviceService().moveDegrees(
            this.degree.mode,
            target,
            this.degreesPerSecond,
        );
    }

    // Stop everything

    stop(): void {
        const wasMoving = this.isMoving;

        this.motion = {
            type: 'idle',
        };

        if (wasMoving && deviceState.connected) {
            deviceService().stop();
        }
    }
}

export const motionState = new MotionController();
