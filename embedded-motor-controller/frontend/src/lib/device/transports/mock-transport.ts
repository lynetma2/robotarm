
import {
    DeviceError,
    type DeviceTransport,
    type TransportEvent,
    type TransportListener,
} from '../device-transport';

import {
    BACKEND,
    DEADMAN_MS,
    type CommandName,
    type CommandParams,
    type CommandResult,
    type ConnectionStatus,
    type DeviceMotion,
    type MotorConfigSet,
    type MotorId,
    type MotorMotionFeedback,
    type MotorPins,
    type MotorSelection,
    type MotionProfile,
} from '../device.types';

export interface MockTransportOptions {
    /** Simulated round-trip latency. */
    latencyMs?: number;

    /** Simulated motion update frequency. */
    taskRateHz?: number;
}

const TASK_HZ = 100;
const MOTOR_IDS: MotorId[] = ['m1', 'm2'];

interface SimulatedMotor {
    angle_deg: number;
    velocity_deg_s: number;
    target_velocity_deg_s: number;
    target_angle_deg: number | null;
    moving: boolean;
    last_jog_command: number;
}

function seedConfig(): MotorConfigSet {
    return {
        schema_version: 3,
        revision: 7,
        count: 2,
        motors: [
            {
                index: 0,
                tmc: {
                    run_current_ma: 800,
                    hold_current_ma: 400,
                    hold_delay: 6,
                    microsteps: 16,
                    stealthchop: true,
                    tpwmthrs: 0,
                    dir_invert: false,
                },
                limits: {
                    max_speed_deg_s: 180,
                    min_speed_deg_s: 1,
                },
                profile: {
                    max_speed_deg_s: 90,
                    acceleration_deg_s2: 360,
                    deceleration_deg_s2: 360,
                },
                pins: {
                    uart_port: 2,
                    tx_gpio: 8,
                    rx_gpio: 7,
                    en_gpio: 4,
                    step_gpio: 1,
                    dir_gpio: 2,
                    baud_rate: 115200,
                    node_address: 0,
                    r_sense_mohm: 110,
                    backend: BACKEND.UART,
                },
                mechanics: {
                    full_steps_per_rev: 200,
                    gear_ratio: 1,
                },
            },
            {
                index: 1,
                tmc: {
                    run_current_ma: 800,
                    hold_current_ma: 400,
                    hold_delay: 6,
                    microsteps: 16,
                    stealthchop: false,
                    tpwmthrs: 0,
                    dir_invert: false,
                },
                limits: {
                    max_speed_deg_s: 180,
                    min_speed_deg_s: 1,
                },
                profile: {
                    max_speed_deg_s: 120,
                    acceleration_deg_s2: 240,
                    deceleration_deg_s2: 480,
                },
                pins: {
                    uart_port: 1,
                    tx_gpio: 35,
                    rx_gpio: 36,
                    en_gpio: 5,
                    step_gpio: 39,
                    dir_gpio: 38,
                    baud_rate: 115200,
                    node_address: 0,
                    r_sense_mohm: 110,
                    backend: BACKEND.STEPDIR,
                },
                mechanics: {
                    full_steps_per_rev: 200,
                    gear_ratio: 1,
                },
            },
        ],
    };
}

function createMotor(): SimulatedMotor {
    return {
        angle_deg: 0,
        velocity_deg_s: 0,
        target_velocity_deg_s: 0,
        target_angle_deg: null,
        moving: false,
        last_jog_command: -Infinity,
    };
}

/**
 * In-memory stand-in for the real device.
 *
 * Implements the same DeviceTransport interface, allowing the runtime,
 * services and UI to run without firmware or a physical controller.
 *
 * Motion is simulated in degrees and degrees/second, using each motor's
 * configured motion profile and dead-man timeout.
 */
export class MockTransport implements DeviceTransport {
    private currentStatus: ConnectionStatus = 'idle';
    private listeners = new Set<TransportListener>();
    private wanted = false;

    private config = seedConfig();
    private active: MotorPins[] = this.config.motors.map(
        (motor) => ({ ...motor.pins }),
    );

    private motors: Record<MotorId, SimulatedMotor> = {
        m1: createMotor(),
        m2: createMotor(),
    };

    private motionTimer: ReturnType<typeof setInterval> | null = null;
    private rebootTimer: ReturnType<typeof setTimeout> | null = null;

    private down = false;

    private readonly latencyMs: number;
    private readonly taskHz: number;

    constructor(options: MockTransportOptions = {}) {
        this.latencyMs = options.latencyMs ?? 25;
        this.taskHz = options.taskRateHz ?? TASK_HZ;
    }

    get status(): ConnectionStatus {
        return this.currentStatus;
    }

    connect(): void {
        this.wanted = true;
        this.setStatus('connecting');

        setTimeout(() => {
            if (!this.wanted) return;

            this.setStatus('open');
            this.startMotion();
        }, 150);
    }

    disconnect(): void {
        this.wanted = false;
        this.stopMotion();
        this.setStatus('closed');
    }

    subscribe(listener: TransportListener): () => void {
        this.listeners.add(listener);
        listener({
            kind: 'status',
            status: this.currentStatus,
        });

        return () => {
            this.listeners.delete(listener);
        };
    }

    send<K extends CommandName>(
        command: K,
        ...args: CommandParams<K> extends void
            ? []
            : [params: CommandParams<K>]
    ): Promise<CommandResult<K>> {
        const params = args[0];

        const frame = JSON.stringify(
            params === undefined
                ? { cmd: command }
                : { cmd: command, ...(params as object) },
        );

        this.emit({
            kind: 'traffic',
            direction: 'out',
            text: frame,
        });

        return new Promise<CommandResult<K>>((resolve, reject) => {
            setTimeout(() => {
                if (this.down || this.currentStatus !== 'open') {
                    reject(new DeviceError('Not connected', 'offline'));
                    return;
                }

                const reply = this.handle(command, params);

                this.emit({
                    kind: 'traffic',
                    direction: 'in',
                    text: JSON.stringify(reply),
                });

                if (reply.ok === false) {
                    reject(
                        new DeviceError(
                            String(reply.error ?? 'Command failed'),
                            String(reply.error ?? 'unknown'),
                            Number(reply.rejected_fields ?? 0),
                        ),
                    );
                    return;
                }

                const { ok: _ok, ...payload } = reply;
                resolve(payload as CommandResult<K>);
            }, this.latencyMs);
        });
    }

    // ---- Test helpers ----------------------------------------------------

    /** Simulate the connection dropping. */
    dropLink(): void {
        this.stopMotion();
        this.setStatus('closed');
    }

    /** Simulate the connection being restored. */
    restoreLink(): void {
        if (this.currentStatus === 'open') return;

        this.setStatus('open');
        this.startMotion();
    }

    // ---- Transport internals --------------------------------------------

    private startMotion(): void {
        if (this.motionTimer) return;

        this.motionTimer = setInterval(
            () => this.tick(),
            1000 / this.taskHz,
        );
    }

    private stopMotion(): void {
        if (this.motionTimer) {
            clearInterval(this.motionTimer);
            this.motionTimer = null;
        }
    }

    private setStatus(status: ConnectionStatus): void {
        if (this.currentStatus === status) return;

        this.currentStatus = status;
        this.emit({ kind: 'status', status });
    }

    private emit(event: TransportEvent): void {
        for (const listener of this.listeners) {
            listener(event);
        }
    }

    private ok(extra: Record<string, unknown> = {}): Record<string, unknown> {
        return { ok: true, ...extra };
    }

    private fail(
        error: string,
        rejectedFields = 0,
    ): Record<string, unknown> {
        return {
            ok: false,
            error,
            rejected_fields: rejectedFields,
        };
    }

    // ---- Motor helpers ---------------------------------------------------

    private motorId(index: number): MotorId | null {
        return index === 0 ? 'm1' : index === 1 ? 'm2' : null;
    }

    private selectedMotorIds(selection?: MotorSelection): MotorId[] {
        if (!selection || selection === 'both') {
            return [...MOTOR_IDS];
        }

        return [selection];
    }

    private getMotorConfig(id: MotorId) {
        return this.config.motors[id === 'm1' ? 0 : 1];
    }

    private getMotorState(id: MotorId): SimulatedMotor {
        return this.motors[id];
    }

    private getMotionFeedback(id: MotorId): MotorMotionFeedback {
        const motor = this.getMotorState(id);

        return {
            angle_deg: motor.angle_deg,
            velocity_deg_s: motor.velocity_deg_s,
            moving: motor.moving,
        };
    }

    private getMotion(): DeviceMotion {
        return {
            motors: {
                m1: this.getMotionFeedback('m1'),
                m2: this.getMotionFeedback('m2'),
            },
        };
    }

    private pinsDiffer(): boolean {
        return this.config.motors.some(
            (motor, index) =>
                JSON.stringify(motor.pins) !==
                JSON.stringify(this.active[index]),
        );
    }

    private setTargetVelocity(
        id: MotorId,
        velocity: number,
    ): void {
        const motor = this.getMotorState(id);

        motor.target_angle_deg = null;
        motor.target_velocity_deg_s = velocity;
    }

    private stopMotors(selection?: MotorSelection): void {
        for (const id of this.selectedMotorIds(selection)) {
            const motor = this.getMotorState(id);

            motor.target_velocity_deg_s = 0;
            motor.target_angle_deg = null;
        }
    }

    private emergencyStopMotors(selection?: MotorSelection): void {
        for (const id of this.selectedMotorIds(selection)) {
            const motor = this.getMotorState(id);

            motor.velocity_deg_s = 0;
            motor.target_velocity_deg_s = 0;
            motor.target_angle_deg = null;
            motor.moving = false;
        }
    }

    private startJog(
        selection: MotorSelection,
        direction: -1 | 1,
    ): void {
        const now = performance.now();

        for (const id of this.selectedMotorIds(selection)) {
            const config = this.getMotorConfig(id);
            const motor = this.getMotorState(id);

            const speed = Math.min(
                config.profile.max_speed_deg_s,
                config.limits.max_speed_deg_s,
            );

            motor.last_jog_command = now;
            this.setTargetVelocity(id, direction * speed);
        }
    }

    private moveTo(
        selection: MotorSelection,
        angle: number,
    ): void {
        for (const id of this.selectedMotorIds(selection)) {
            const motor = this.getMotorState(id);

            motor.target_angle_deg = angle;
            motor.target_velocity_deg_s = 0;
        }
    }

    private moveBy(
        selection: MotorSelection,
        angle: number,
    ): void {
        for (const id of this.selectedMotorIds(selection)) {
            const motor = this.getMotorState(id);

            motor.target_angle_deg = motor.angle_deg + angle;
            motor.target_velocity_deg_s = 0;
        }
    }

    // ---- Command handling ------------------------------------------------

    private handle(
        command: CommandName,
        params: unknown,
    ): Record<string, unknown> {
        const p = (params ?? {}) as Record<string, any>;

        const motorIndex = Number(p.motor ?? 0);
        const motorId = this.motorId(motorIndex);
        const motorConfig = motorId
            ? this.getMotorConfig(motorId)
            : null;

        switch (command) {
            // Device information and configuration -----------------------

            case 'get_config':
                return this.ok({
                    config: structuredClone(this.config),
                    reboot_required: this.pinsDiffer(),
                });

            case 'get_info':
                return this.ok({
                    info: {
                        project_name: 'embedded-motor-controller',
                        version: '1.0.0-mock',
                        idf_version: 'v6.0.2',
                        chip: 'ESP32-S3',
                        ip: '192.168.4.1',
                        ssid: 'MotorBench',
                        uptime_s: Math.floor(performance.now() / 1000),
                        free_heap: 186432,
                    },
                });

            case 'get_pins':
                if (!motorConfig || !motorId) {
                    return this.fail('bad_motor');
                }

                return this.ok({
                    motor: motorIndex,
                    desired: motorConfig.pins,
                    active: this.active[motorIndex],
                    reboot_required: this.pinsDiffer(),
                });

            case 'get_limits':
                if (!motorConfig || !motorId) {
                    return this.fail('bad_motor');
                }

                return this.ok({
                    motor: motorIndex,
                    limits: motorConfig.limits,
                });

            case 'get_motion_profile':
                if (!motorConfig || !motorId) {
                    return this.fail('bad_motor');
                }

                return this.ok({
                    motor: motorIndex,
                    profile: motorConfig.profile,
                });

            case 'get_state':
                if (!motorConfig || !motorId) {
                    return this.fail('bad_motor');
                }

                return this.ok({
                    state: {
                        effective: motorConfig.tmc,
                        verified_fields: 0,
                        shadowed_fields: 0x7f,
                    },
                });

            case 'get_motion':
                return this.ok({
                    motion: this.getMotion(),
                });

            // TMC configuration ------------------------------------------

            case 'update_tmc': {
                if (!motorConfig) return this.fail('bad_motor');

                const tmc = {
                    ...motorConfig.tmc,
                    ...p.fields,
                };

                const microsteps = tmc.microsteps;

                if (
                    tmc.run_current_ma < 1 ||
                    tmc.run_current_ma > 2000 ||
                    tmc.hold_current_ma > tmc.run_current_ma ||
                    microsteps < 1 ||
                    microsteps > 256 ||
                    (microsteps & (microsteps - 1)) !== 0
                ) {
                    return this.fail('ESP_ERR_INVALID_ARG', 0xa);
                }

                motorConfig.tmc = tmc;
                this.config.revision++;

                return this.ok({
                    new_revision: this.config.revision,
                });
            }

            // Motion limits and profile ----------------------------------

            case 'set_limits': {
                if (!motorConfig) return this.fail('bad_motor');

                const limits = {
                    ...motorConfig.limits,
                    ...p.fields,
                };

                if (
                    limits.max_speed_deg_s <= 0 ||
                    limits.min_speed_deg_s < 0 ||
                    limits.min_speed_deg_s > limits.max_speed_deg_s
                ) {
                    return this.fail('ESP_ERR_INVALID_ARG', 0x3);
                }

                motorConfig.limits = limits;
                this.config.revision++;

                return this.ok({
                    new_revision: this.config.revision,
                    reboot_required: this.pinsDiffer(),
                });
            }

            case 'set_motion_profile': {
                if (!motorConfig) return this.fail('bad_motor');

                const profile = {
                    ...motorConfig.profile,
                    ...(p.profile ?? p.fields ?? {}),
                } as MotionProfile;

                if (
                    profile.max_speed_deg_s <= 0 ||
                    profile.acceleration_deg_s2 <= 0 ||
                    profile.deceleration_deg_s2 <= 0 ||
                    profile.max_speed_deg_s >
                    motorConfig.limits.max_speed_deg_s
                ) {
                    return this.fail('ESP_ERR_INVALID_ARG', 0x7);
                }

                motorConfig.profile = profile;
                this.config.revision++;

                return this.ok({
                    new_revision: this.config.revision,
                });
            }

            // Pin configuration ------------------------------------------

            case 'set_pins': {
                if (!motorConfig) return this.fail('bad_motor');

                const fields = p.fields ?? {};
                const pins = { ...motorConfig.pins } as Record<string, any>;
                const mechanics = {
                    ...motorConfig.mechanics,
                } as Record<string, any>;

                for (const key of Object.keys(fields)) {
                    if (
                        key === 'full_steps_per_rev' ||
                        key === 'gear_ratio'
                    ) {
                        mechanics[key] = fields[key];
                    } else {
                        pins[key] = fields[key];
                    }
                }

                const gpioOk = (value: number) =>
                    Number.isInteger(value) &&
                    value >= 0 &&
                    value <= 48 &&
                    !(value >= 22 && value <= 25) &&
                    !(value >= 26 && value <= 32) &&
                    ![0, 3, 45, 46].includes(value);

                if (
                    ![
                        pins.tx_gpio,
                        pins.rx_gpio,
                        pins.en_gpio,
                        pins.step_gpio,
                        pins.dir_gpio,
                    ].every(gpioOk)
                ) {
                    return this.fail('ESP_ERR_INVALID_ARG', 0x3e);
                }

                if (
                    mechanics.full_steps_per_rev < 1 ||
                    mechanics.full_steps_per_rev > 4096 ||
                    mechanics.gear_ratio <= 0
                ) {
                    return this.fail('ESP_ERR_INVALID_ARG');
                }

                motorConfig.pins = pins as MotorPins;
                motorConfig.mechanics =
                    mechanics as typeof motorConfig.mechanics;

                this.config.revision++;

                return this.ok({
                    new_revision: this.config.revision,
                    reboot_required: this.pinsDiffer(),
                });
            }

            case 'set_backend': {
                if (!motorConfig) return this.fail('bad_motor');

                motorConfig.pins.backend = p.backend;
                this.config.revision++;

                return this.ok({
                    new_revision: this.config.revision,
                    reboot_required: this.pinsDiffer(),
                });
            }

            // Motion commands ---------------------------------------------

            case 'jog': {
                const selection = p.motors as MotorSelection;
                const direction = Number(p.direction);

                if (
                    !['m1', 'm2', 'both'].includes(selection) ||
                    (direction !== -1 && direction !== 1)
                ) {
                    return this.fail('invalid_jog');
                }

                this.startJog(selection, direction);
                return this.ok();
            }

            case 'stop':
                this.stopMotors(p.motors as MotorSelection | undefined);
                return this.ok();

            case 'emergency_stop':
                this.emergencyStopMotors(
                    p.motors as MotorSelection | undefined,
                );
                return this.ok();

            case 'move_to': {
                const selection = p.motors as MotorSelection;
                const angle = Number(p.angle_deg);

                if (
                    !['m1', 'm2', 'both'].includes(selection) ||
                    !Number.isFinite(angle)
                ) {
                    return this.fail('invalid_move');
                }

                this.moveTo(selection, angle);
                return this.ok();
            }

            case 'move_by': {
                const selection = p.motors as MotorSelection;
                const angle = Number(p.angle_deg);

                if (
                    !['m1', 'm2', 'both'].includes(selection) ||
                    !Number.isFinite(angle)
                ) {
                    return this.fail('invalid_move');
                }

                this.moveBy(selection, angle);
                return this.ok();
            }

            case 'set_zero': {
                const selection = p.motors as MotorSelection | undefined;
                const ids = this.selectedMotorIds(selection);

                if (ids.some((id) => this.getMotorState(id).moving)) {
                    return this.fail('motor_busy');
                }

                for (const id of ids) {
                    const motor = this.getMotorState(id);
                    motor.angle_deg = 0;
                    motor.target_angle_deg = null;
                }

                return this.ok();
            }

            // Device lifecycle --------------------------------------------

            case 'commit':
                return this.ok();

            case 'reset':
                this.config = seedConfig();
                this.active = this.config.motors.map(
                    (motor) => ({ ...motor.pins }),
                );
                this.motors = {
                    m1: createMotor(),
                    m2: createMotor(),
                };

                this.config.revision++;

                return this.ok();

            case 'reboot':
                this.down = true;
                this.stopMotion();
                this.setStatus('closed');

                if (this.rebootTimer) {
                    clearTimeout(this.rebootTimer);
                }

                this.rebootTimer = setTimeout(() => {
                    this.down = false;

                    this.active = this.config.motors.map(
                        (motor) => ({ ...motor.pins }),
                    );

                    this.motors = {
                        m1: createMotor(),
                        m2: createMotor(),
                    };

                    if (this.wanted) {
                        this.setStatus('open');
                        this.startMotion();
                    }
                }, 2600);

                return this.ok();

            default:
                return this.fail('unknown_cmd');
        }
    }

    // ---- Motion simulation -----------------------------------------------

    private tick(): void {
        if (this.down) return;

        const dt = 1 / this.taskHz;
        const now = performance.now();

        for (const id of MOTOR_IDS) {
            const motor = this.getMotorState(id);
            const config = this.getMotorConfig(id);
            const profile = config.profile;

            // Jog is maintained by repeated heartbeat commands.
            if (
                motor.target_angle_deg === null &&
                motor.target_velocity_deg_s !== 0 &&
                now - motor.last_jog_command > DEADMAN_MS
            ) {
                motor.target_velocity_deg_s = 0;
            }

            let targetVelocity = motor.target_velocity_deg_s;

            // Position moves calculate a velocity target from the
            // remaining distance and configured deceleration.
            if (motor.target_angle_deg !== null) {
                const distance =
                    motor.target_angle_deg - motor.angle_deg;

                const direction = Math.sign(distance);
                const remaining = Math.abs(distance);

                if (remaining < 0.01 && Math.abs(motor.velocity_deg_s) < 0.1) {
                    motor.angle_deg = motor.target_angle_deg;
                    motor.target_angle_deg = null;
                    motor.velocity_deg_s = 0;
                    motor.target_velocity_deg_s = 0;
                    motor.moving = false;
                    continue;
                }

                const stoppingSpeed = Math.sqrt(
                    2 * profile.deceleration_deg_s2 * remaining,
                );

                const speed = Math.min(
                    profile.max_speed_deg_s,
                    config.limits.max_speed_deg_s,
                    stoppingSpeed,
                );

                targetVelocity = direction * speed;
            }

            const current = motor.velocity_deg_s;

            const reversing =
                current !== 0 &&
                targetVelocity !== 0 &&
                Math.sign(current) !== Math.sign(targetVelocity);

            const slowing =
                targetVelocity === 0 ||
                reversing ||
                Math.abs(targetVelocity) < Math.abs(current);

            const acceleration = slowing
                ? profile.deceleration_deg_s2
                : profile.acceleration_deg_s2;

            const step = acceleration * dt;

            if (current < targetVelocity) {
                motor.velocity_deg_s = Math.min(
                    targetVelocity,
                    current + step,
                );
            } else if (current > targetVelocity) {
                motor.velocity_deg_s = Math.max(
                    targetVelocity,
                    current - step,
                );
            }

            // Prevent crossing through zero when reversing direction.
            if (
                reversing &&
                Math.sign(motor.velocity_deg_s) !== Math.sign(current)
            ) {
                motor.velocity_deg_s = 0;
            }

            const previousAngle = motor.angle_deg;
            motor.angle_deg += motor.velocity_deg_s * dt;

            if (motor.target_angle_deg !== null) {
                const target = motor.target_angle_deg;
                const crossed =
                    (previousAngle <= target && motor.angle_deg >= target) ||
                    (previousAngle >= target && motor.angle_deg <= target);

                if (crossed) {
                    motor.angle_deg = target;
                    motor.velocity_deg_s = 0;
                    motor.target_velocity_deg_s = 0;
                    motor.target_angle_deg = null;
                }
            }

            motor.moving = Math.abs(motor.velocity_deg_s) > 0.01;
        }
    }
}
