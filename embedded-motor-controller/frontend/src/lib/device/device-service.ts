import type { DeviceTransport } from './device-transport';
import { DeviceError } from './device-transport';
import {
    JOG_HEARTBEAT_MS,
    type DeviceInfo,
    type LimitsPatch,
    type MotorScope,
    type PinsPatch,
    type TmcPatch,
} from './device.types';

/**
 * Use-cases the panels call. Knows nothing about WebSocket,
 * and nothing about Svelte.
 */
export class DeviceService {
    private jogTimer: ReturnType<typeof setInterval> | null = null;
    private jogDirection = 0;
    private jogSpeed = 0;

    constructor(private readonly transport: DeviceTransport) {}

    // ---- reads ----------------------------------------------------------

    getConfig() {
        return this.transport.send('get_config');
    }

    getPins(motor: number) {
        return this.transport.send('get_pins', { motor });
    }

    getLimits(motor: number) {
        return this.transport.send('get_limits', { motor });
    }

    getState(motor: number) {
        return this.transport.send('get_state', { motor });
    }

    getMotion() {
        return this.transport.send('get_motion');
    }

    getJogInfo() {
        return this.transport.send('jog_info');
    }

    /** Optional on older firmware — absent means null, not an error. */
    async getInfo(): Promise<DeviceInfo | null> {
        try {
            const { info } = await this.transport.send('get_info');
            return info;
        } catch (error) {
            if (error instanceof DeviceError && error.code === 'unknown_cmd') return null;
            throw error;
        }
    }

    // ---- writes ---------------------------------------------------------

    updateTmc(motor: number, fields: TmcPatch, applyNow = true, persist = true) {
        return this.transport.send('update_tmc', {
            motor,
            fields,
            apply_now: applyNow,
            persist,
        });
    }

    setLimits(motor: number, fields: LimitsPatch) {
        return this.transport.send('set_limits', { motor, fields });
    }

    setPins(motor: number, fields: PinsPatch) {
        return this.transport.send('set_pins', { motor, fields });
    }

    setBackend(motor: number, backend: 'uart' | 'stepdir') {
        return this.transport.send('set_backend', { motor, backend });
    }

    setProfile(profile: MotorScope) {
        return this.transport.send('set_profile', { profile });
    }

    commit() {
        return this.transport.send('commit');
    }

    reset() {
        return this.transport.send('reset');
    }

    reboot() {
        return this.transport.send('reboot');
    }

    // ---- motion ---------------------------------------------------------
    //
    // The heartbeat lives here rather than in a panel: it must survive the
    // panel unmounting, and the firmware stops the motor if it ever lapses.

    get isJogging(): boolean {
        return this.jogDirection !== 0;
    }

    startJog(direction: -1 | 1, speedUsteps: number): void {
        this.jogDirection = direction;
        this.jogSpeed = Math.abs(Math.round(speedUsteps));

        this.pushJog();

        if (!this.jogTimer) {
            this.jogTimer = setInterval(() => this.pushJog(), JOG_HEARTBEAT_MS);
        }
    }

    setJogSpeed(speedUsteps: number): void {
        this.jogSpeed = Math.abs(Math.round(speedUsteps));
        if (this.isJogging) this.pushJog();
    }

    stopJog(): void {
        this.jogDirection = 0;

        if (this.jogTimer) {
            clearInterval(this.jogTimer);
            this.jogTimer = null;
        }

        this.transport.send('jog_stop').catch(() => {
            /* firmware dead-man already covers a dropped link */
        });
    }

    dispose(): void {
        this.stopJog();
    }

    private pushJog(): void {
        if (!this.isJogging) return;

        this.transport
            .send('jog', { speed: this.jogDirection * this.jogSpeed })
            .catch(() => {
                /* transient failures are absorbed by the dead-man window */
            });
    }
}