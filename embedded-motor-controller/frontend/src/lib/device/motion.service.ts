import type { DeviceTransport } from './device-transport';

import {
    JOG_HEARTBEAT_MS,
    MOTION_POLL_INTERVAL_MS,
    type CommandParams,
    type DeviceMotion,
    type MotorSelection,
} from './device.types';

type ActiveJog = CommandParams<'jog'>;

export class MotionService {
    private jogTimer: ReturnType<typeof setInterval> | null = null;
    private activeJog: ActiveJog | null = null;
    private heartbeatInFlight = false;
    private jogSession = 0;
    private motionPollSession = 0;

    private motionPollTimer: ReturnType<typeof setInterval> | null = null;
    private motionPollingInFlight = false;

    private motionUpdateCallback:
        | ((motion: DeviceMotion) => void)
        | null = null;

    private motionErrorCallback:
        | ((error: unknown) => void)
        | null = null;

    constructor(
        private readonly transport: DeviceTransport,
    ) {}

    // ---- Motion feedback --------------------------------------------------

    /**
     * Get the latest motion feedback from firmware.
     */
    async getMotion(): Promise<DeviceMotion> {
        const { motion } = await this.transport.send('get_motion');
        return motion;
    }

    /**
     * Start periodically retrieving motion feedback.
     *
     * An immediate update is requested before the polling interval begins.
     * Calling this again replaces the existing callbacks without creating
     * another polling interval.
     */
    startMotionPolling(
        onUpdate: (motion: DeviceMotion) => void,
        onError?: (error: unknown) => void,
    ): void {
        this.motionUpdateCallback = onUpdate;
        this.motionErrorCallback = onError ?? null;

        if (this.motionPollTimer) {
            return;
        }

        const session = ++this.motionPollSession;

        void this.refreshMotion(session);

        this.motionPollTimer = setInterval(
            () => this.refreshMotion(session),
            MOTION_POLL_INTERVAL_MS,
        );
    }

    /**
     * Stop motion feedback polling.
     */
    stopMotionPolling(): void {
        this.motionPollSession++;

        if (this.motionPollTimer) {
            clearInterval(this.motionPollTimer);
            this.motionPollTimer = null;
        }

        this.motionUpdateCallback = null;
        this.motionErrorCallback = null;
    }

    // ---- Jog --------------------------------------------------------------

    /**
     * Whether this service currently has an active jog command.
     *
     * This describes the commanded state, not measured physical movement.
     */
    get isJogging(): boolean {
        return this.activeJog !== null;
    }

    /**
     * Returns a copy of the active jog command, if any.
     */
    get currentJog(): ActiveJog | null {
        return this.activeJog
            ? { ...this.activeJog }
            : null;
    }

    /**
     * Start jogging in the requested direction.
     *
     * Speed and ramping are determined by the selected motor's
     * configured motion profile in firmware.
     *
     * The first command is sent immediately. The heartbeat starts
     * after that command succeeds.
     */
    async startJog(
        command: CommandParams<'jog'>,
    ): Promise<void> {
        this.cancelJogSession();

        const session = this.jogSession;

        this.activeJog = { ...command };

        try {
            await this.pushJog(command);

            // Do not start a heartbeat if another command replaced this jog
            // while the initial request was in flight.
            if (
                session !== this.jogSession ||
                !this.activeJog
            ) {
                return;
            }

            this.jogTimer = setInterval(
                () => this.refreshJog(),
                JOG_HEARTBEAT_MS,
            );
        } catch (error) {
            if (session === this.jogSession) {
                this.cancelJogSession();
            }

            throw error;
        }
    }

    /**
     * Stop the active jog, or any other active motion if no selection
     * is provided.
     *
     * This is a controlled stop using configured deceleration.
     *
     * If the stop selection overlaps an active jog, the entire jog
     * heartbeat session is cancelled. This prevents subsequent heartbeat
     * commands from reasserting motion on a motor being stopped.
     */
    async stop(
        motors?: MotorSelection,
    ): Promise<void> {
        if (
            !motors ||
            (this.activeJog && this.selectionsOverlap(
                this.activeJog.motors,
                motors,
            ))
        ) {
            this.cancelJogSession();
        }

        await this.transport.send(
            'stop',
            motors ? { motors } : {},
        );
    }

    /**
     * Stop as quickly as the hardware safely allows.
     *
     * This is intentionally separate from a controlled stop.
     */
    async emergencyStop(
        motors?: MotorSelection,
    ): Promise<void> {
        this.cancelJogSession();

        await this.transport.send(
            'emergency_stop',
            motors ? { motors } : {},
        );
    }

    // ---- Positioning ------------------------------------------------------

    /**
     * Move to an absolute angular position.
     *
     * This is an autonomous firmware operation and does not use
     * the jog heartbeat.
     */
    async moveTo(
        command: CommandParams<'move_to'>,
    ): Promise<void> {
        this.cancelJogSession();

        await this.transport.send('move_to', command);
    }

    /**
     * Move by a relative angular distance.
     *
     * Positive and negative angles determine direction.
     */
    async moveBy(
        command: CommandParams<'move_by'>,
    ): Promise<void> {
        this.cancelJogSession();

        await this.transport.send('move_by', command);
    }

    /**
     * Set the position reference to zero.
     *
     * This does not physically move or home the motors.
     */
    async setZero(
        motors?: MotorSelection,
    ): Promise<void> {
        await this.transport.send(
            'set_zero',
            motors ? { motors } : {},
        );
    }

    // ---- Lifecycle --------------------------------------------------------

    /**
     * Stop polling, stop the jog heartbeat, and request a controlled stop.
     *
     * Call when the device connection/service is being disposed,
     * not when an individual UI panel is unmounted.
     */
    dispose(): void {
        this.stopMotionPolling();
        this.cancelJogSession();

        this.transport.send('stop', {}).catch(() => {
            // The firmware dead-man timer protects against a dropped link.
        });
    }

    // ---- Private jog helpers ---------------------------------------------

    private async pushJog(
        command: ActiveJog,
    ): Promise<void> {
        await this.transport.send('jog', command);
    }

    /**
     * Avoid overlapping heartbeat requests if transport latency
     * exceeds the heartbeat interval.
     */
    private async refreshJog(): Promise<void> {
        if (!this.activeJog || this.heartbeatInFlight) {
            return;
        }

        const command = { ...this.activeJog };

        this.heartbeatInFlight = true;

        try {
            await this.pushJog(command);
        } catch {
            /**
             * A transient failure is tolerated here.
             * If communication does not recover, the firmware dead-man
             * timer will stop the motor.
             */
        } finally {
            this.heartbeatInFlight = false;
        }
    }

    /**
     * Invalidates the current jog session and clears its heartbeat.
     */
    private cancelJogSession(): void {
        this.jogSession += 1;
        this.activeJog = null;

        if (this.jogTimer) {
            clearInterval(this.jogTimer);
            this.jogTimer = null;
        }
    }

    // ---- Private feedback helpers ----------------------------------------

    private async refreshMotion(
        session: number,
    ): Promise<void> {
        if (
            session !== this.motionPollSession ||
            this.motionPollingInFlight
        ) {
            return;
        }

        this.motionPollingInFlight = true;

        try {
            const motion = await this.getMotion();

            if (session !== this.motionPollSession) {
                return;
            }

            this.motionUpdateCallback?.(motion);
        } catch (error) {
            if (session === this.motionPollSession) {
                this.motionErrorCallback?.(error);
            }
        } finally {
            this.motionPollingInFlight = false;
        }
    }

    // ---- Private utilities -----------------------------------------------

    private selectionsOverlap(
        first: MotorSelection,
        second: MotorSelection,
    ): boolean {
        if (first === 'both' || second === 'both') {
            return true;
        }

        return first === second;
    }
}