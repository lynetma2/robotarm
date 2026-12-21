import { deviceState } from '$lib/device/device-state.svelte';
import {
    motionService,
    tuningService,
} from '$lib/device/device-runtime';

import type {
    Direction,
    MotorId,
    MotorSelection,
    MotionProfile,
} from '$lib/device/device.types';

import type {
    DegreeMode,
    DegreeSettings,
    JogDirection,
    JogMode,
    MotionState,
    ScopeKey,
} from './motion.types';

class MotionController {
    // Configuration

    scope = $state<ScopeKey>('m1');

    degree = $state<DegreeSettings>({
        mode: 'moveAmount',
        moveTo: 0,
        moveAmount: 90,
    });

    // Active UI motion intent

    motion = $state<MotionState>({
        type: 'idle',
    });

    private degreeMotionSeen = false;

    // Derived properties

    get motorIds(): number[] {
        return this.scope === 'both'
            ? [0, 1]
            : [this.scope === 'm2' ? 1 : 0];
    }

    private get selectedMotorIds(): MotorId[] {
        return this.motorIds.map((id) => id === 0 ? 'm1' : 'm2');
    }

    get primaryId(): number {
        return this.motorIds[0];
    }

    get maxDegreesPerSecond(): number {
        const limits = this.motorIds.map(
            (id) => deviceState.motor(id)?.limits.max_speed_deg_s,
        );

        if (limits.some((value) => typeof value !== 'number')) {
            return 0;
        }

        return Math.min(...limits as number[]);
    }

    get degreesPerSecond(): number {
        const speeds = this.motorIds.map(
            (id) => deviceState.motor(id)?.profile.max_speed_deg_s,
        );

        if (speeds.some((value) => typeof value !== 'number')) {
            return 0;
        }

        return Math.min(...speeds as number[]);
    }

    get isMoving(): boolean {
        return (
            this.motion.type !== 'idle' ||
            this.motorIds.some((id) => {
                const motor = id === 0 ? 'm1' : 'm2';
                return deviceState.motion.motors[motor].moving;
            })
        );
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

        if (this.motion.type === 'idle') {
            return this.isMoving ? 'Moving' : 'Idle';
        }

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

        // BACKEND.STEPDIR = 0, BACKEND.UART = 1
        return codes[0] === 0 ? 'STEP/DIR' : 'UART';
    }

    get position(): { m1: number; m2: number } {
        return {
            m1: deviceState.motion.motors.m1.angle_deg,
            m2: deviceState.motion.motors.m2.angle_deg,
        };
    }

    get primaryPosition(): number {
        return this.scope === 'm2'
            ? this.position.m2
            : this.position.m1;
    }

    get positions(): number[] {
        return this.motorIds.map((id) =>
            id === 0 ? this.position.m1 : this.position.m2,
        );
    }

    // Configuration actions

    setScope(scope: ScopeKey): void {
        if (!deviceState.connected || this.isMoving) return;

        this.scope = scope;
    }

    setSpeed(value: number): void {
        if (!Number.isFinite(value) || !this.canMove || this.isMoving) {
            return;
        }

        const speed = Math.max(
            0,
            Math.min(value, this.maxDegreesPerSecond),
        );

        void this.updateProfileSpeed(speed);
    }

    private async updateProfileSpeed(speed: number): Promise<void> {
        try {
            for (const id of this.motorIds) {
                const motor = deviceState.motor(id);

                if (!motor) continue;

                const motorId: MotorId = id === 0 ? 'm1' : 'm2';

                const profile: MotionProfile = {
                    ...motor.profile,
                    max_speed_deg_s: speed,
                };

                await tuningService().setMotionProfile(
                    motorId,
                    profile,
                );

                // Keep the local configuration in sync with the
                // successfully updated firmware profile.
                motor.profile = profile;
            }
        } catch (error) {
            deviceState.lastError =
                error instanceof Error ? error.message : String(error);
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

        motionService().startJog({
            motors: this.scope,
            direction,
        });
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

        motionService().startJog({
            motors: this.scope,
            direction,
        });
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

        this.degreeMotionSeen = false;

        this.motion = {
            type: 'degree',
            mode: this.degree.mode,
            target,
        };

        if (this.degree.mode === 'moveTo') {
            motionService().moveTo({
                motors: this.scope,
                angle_deg: target,
            });
        } else {
            motionService().moveBy({
                motors: this.scope,
                angle_deg: target,
            });
        }
    }

    /**
     * Called by the panel when new device feedback arrives.
     * A degree move stays active until feedback reports that it
     * has started and subsequently finished.
     */
    syncFeedback(): void {
        if (this.motion.type !== 'degree') return;

        const selectedMotors = this.selectedMotorIds;

        const anyMoving = selectedMotors.some(
            (id) => deviceState.motion.motors[id].moving,
        );

        if (anyMoving) {
            this.degreeMotionSeen = true;
            return;
        }

        if (this.degreeMotionSeen) {
            this.motion = { type: 'idle' };
            this.degreeMotionSeen = false;
        }
    }

    // Position reference

    setZero(): void {
        if (!this.canMove || this.isMoving) return;

        motionService().setZero(this.scope);
    }

    // Stop everything

    stop(): void {
        const shouldStop = this.isMoving;

        this.motion = {
            type: 'idle',
        };

        this.degreeMotionSeen = false;

        if (shouldStop && deviceState.connected) {
            motionService().stop();
        }
    }
}

export const motionState = new MotionController();