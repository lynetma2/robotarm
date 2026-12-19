import { DeviceError, type DeviceTransport, type TransportEvent, type TransportListener } from '../device-transport';
import {
    BACKEND,
    DEADMAN_MS,
    type CommandName,
    type CommandParams,
    type CommandResult,
    type ConnectionStatus,
    type DeviceMotion,
    type MotorConfigSet,
    type MotorPins,
} from '../device.types';

export interface MockTransportOptions {
    /** Simulated round-trip latency. */
    latencyMs?: number;
    taskRateHz?: number;
}

const TASK_HZ = 100;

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
                    max_speed_usteps_s: 20000,
                    accel_usteps_s2: 100000,
                    min_speed_usteps_s: 100,
                    decel_usteps_s2: 100000,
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
                mechanics: { full_steps_per_rev: 200, gear_ratio: 1 },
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
                    max_speed_usteps_s: 20000,
                    accel_usteps_s2: 60000,
                    min_speed_usteps_s: 100,
                    decel_usteps_s2: 160000,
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
                mechanics: { full_steps_per_rev: 200, gear_ratio: 1 },
            },
        ],
    };
}

/**
 * In-memory stand-in for the bench. Implements the same port as the real
 * transport, so the service, runtime and every panel run unchanged.
 * Motion ramps with the firmware's accel/decel and dead-man behaviour.
 */
export class MockTransport implements DeviceTransport {
    private currentStatus: ConnectionStatus = 'idle';
    private listeners = new Set<TransportListener>();
    private wanted = false;

    private seq = 0;
    private config = seedConfig();
    private active: MotorPins[] = this.config.motors.map((m) => ({ ...m.pins }));
    private motion: DeviceMotion = { current: 0, target: 0, profile: 0 };
    private lastCmd = -1e9;
    private down = false;

    private motionTimer: ReturnType<typeof setInterval> | null = null;
    private rebootTimer: ReturnType<typeof setTimeout> | null = null;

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
        listener({ kind: 'status', status: this.currentStatus });

        return () => {
            this.listeners.delete(listener);
        };
    }

    send<K extends CommandName>(
        command: K,
        ...args: CommandParams<K> extends void ? [] : [params: CommandParams<K>]
    ): Promise<CommandResult<K>> {
        const params = args[0];

        const frame = JSON.stringify(
            params === undefined ? { cmd: command } : { cmd: command, ...(params as object) },
        );
        this.emit({ kind: 'traffic', direction: 'out', text: frame });

        return new Promise<CommandResult<K>>((resolve, reject) => {
            setTimeout(() => {
                if (this.down || this.currentStatus !== 'open') {
                    reject(new DeviceError('Not connected', 'offline'));
                    return;
                }

                const reply = this.handle(command, params);
                this.emit({ kind: 'traffic', direction: 'in', text: JSON.stringify(reply) });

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

    // ---- test helpers ----------------------------------------------------

    /** Simulate the link dropping; the runtime sees 'closed'. */
    dropLink(): void {
        this.stopMotion();
        this.setStatus('closed');
    }

    /** Simulate the link coming back; the runtime re-syncs. */
    restoreLink(): void {
        if (this.currentStatus === 'open') return;
        this.setStatus('open');
        this.startMotion();
    }

    // ---- internals -------------------------------------------------------

    private startMotion(): void {
        if (this.motionTimer) return;
        this.motionTimer = setInterval(() => this.tick(), 1000 / this.taskHz);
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
        for (const listener of this.listeners) listener(event);
    }

    private ok(extra: Record<string, unknown> = {}): Record<string, unknown> {
        return { ok: true, ...extra };
    }

    private fail(error: string, rejectedFields = 0): Record<string, unknown> {
        return { ok: false, error, rejected_fields: rejectedFields };
    }

    private handle(command: CommandName, params: unknown): Record<string, unknown> {
        const p = (params ?? {}) as Record<string, any>;
        const motor = this.config.motors[Number(p.motor ?? 0)];

        switch (command) {
            case 'get_config':
                return this.ok({
                    config: structuredClone(this.config),
                    reboot_required: this.pinsDiffer(),
                });

            case 'get_pins':
                if (!motor) return this.fail('bad_motor');
                return this.ok({
                    motor: motor.index,
                    desired: motor.pins,
                    active: this.active[motor.index],
                    reboot_required: this.pinsDiffer(),
                });

            case 'get_limits':
                if (!motor) return this.fail('bad_motor');
                return this.ok({ motor: motor.index, limits: motor.limits });

            case 'get_state':
                if (!motor) return this.fail('bad_motor');
                return this.ok({
                    state: {
                        effective: motor.tmc,
                        verified_fields: 0,
                        shadowed_fields: 0x7f,
                    },
                });

            case 'get_motion':
                return this.ok({ motion: { ...this.motion } });

            case 'jog_info':
                return this.ok({
                    max_speed: Math.max(...this.config.motors.map((m) => m.limits.max_speed_usteps_s)),
                    task_rate_hz: this.taskHz,
                });

            case 'get_info':
                return this.ok({
                    info: {
                        project_name: 'embedded-motor-controller',
                        version: '0.9.0-mock',
                        idf_version: 'v6.0.2',
                        chip: 'ESP32-S3',
                        ip: '192.168.4.1',
                        ssid: 'MotorBench',
                        uptime_s: Math.floor(performance.now() / 1000),
                        free_heap: 186432,
                    },
                });

            case 'update_tmc': {
                if (!motor) return this.fail('bad_motor');
                const tmc = { ...motor.tmc, ...p.fields };
                const ms = tmc.microsteps;
                if (
                    tmc.run_current_ma < 1 ||
                    tmc.run_current_ma > 2000 ||
                    tmc.hold_current_ma > tmc.run_current_ma ||
                    ms < 1 || ms > 256 || (ms & (ms - 1)) !== 0
                ) {
                    return this.fail('ESP_ERR_INVALID_ARG', 0xa);
                }
                motor.tmc = tmc;
                this.config.revision++;
                return this.ok({ new_revision: this.config.revision });
            }

            case 'set_limits': {
                if (!motor) return this.fail('bad_motor');
                const limits = { ...motor.limits, ...p.fields };
                if (
                    limits.max_speed_usteps_s < 1 ||
                    limits.accel_usteps_s2 < 1 ||
                    limits.decel_usteps_s2 < 1 ||
                    limits.min_speed_usteps_s < 0 ||
                    limits.min_speed_usteps_s > limits.max_speed_usteps_s
                ) {
                    return this.fail('ESP_ERR_INVALID_ARG', 0xf);
                }
                motor.limits = limits;
                this.config.revision++;
                return this.ok({ new_revision: this.config.revision, reboot_required: this.pinsDiffer() });
            }

            case 'set_pins': {
                if (!motor) return this.fail('bad_motor');
                const fields = p.fields ?? {};
                const pins = { ...motor.pins } as Record<string, any>;
                const mechanics = { ...motor.mechanics } as Record<string, any>;

                for (const key of Object.keys(fields)) {
                    if (key === 'full_steps_per_rev' || key === 'gear_ratio') {
                        mechanics[key] = fields[key];
                    } else {
                        pins[key] = fields[key];
                    }
                }

                const gpioOk = (v: number) =>
                    Number.isInteger(v) && v >= 0 && v <= 48 &&
                    !(v >= 22 && v <= 25) && !(v >= 26 && v <= 32) &&
                    ![0, 3, 45, 46].includes(v);

                if (![pins.tx_gpio, pins.rx_gpio, pins.en_gpio, pins.step_gpio, pins.dir_gpio].every(gpioOk)) {
                    return this.fail('ESP_ERR_INVALID_ARG', 0x3e);
                }
                if (mechanics.full_steps_per_rev < 1 || mechanics.full_steps_per_rev > 4096 || mechanics.gear_ratio <= 0) {
                    return this.fail('ESP_ERR_INVALID_ARG');
                }

                motor.pins = pins as MotorPins;
                motor.mechanics = mechanics as typeof motor.mechanics;
                this.config.revision++;
                return this.ok({ new_revision: this.config.revision, reboot_required: this.pinsDiffer() });
            }

            case 'set_backend': {
                if (!motor) return this.fail('bad_motor');
                motor.pins.backend = p.backend === 'stepdir' ? BACKEND.STEPDIR : BACKEND.UART;
                this.config.revision++;
                return this.ok({ new_revision: this.config.revision, reboot_required: this.pinsDiffer() });
            }

            case 'set_profile': {
                const map: Record<string, number> = { m1: 0, m2: 1, both: 2 };
                if (!(p.profile in map)) return this.fail('bad_profile');
                this.motion.profile = map[p.profile];
                this.motion.current = 0;
                return this.ok();
            }

            case 'jog':
                this.motion.target = Number(p.speed) || 0;
                this.lastCmd = performance.now();
                return this.ok();

            case 'jog_stop':
                this.motion.target = 0;
                this.lastCmd = performance.now();
                return this.ok();

            case 'commit':
                return this.ok();

            case 'reset': {
                const profile = this.motion.profile;
                this.config = seedConfig();
                this.active = this.config.motors.map((m) => ({ ...m.pins }));
                this.motion = { current: 0, target: 0, profile };
                this.config.revision++;
                return this.ok();
            }

            case 'reboot':
                this.down = true;
                this.stopMotion();
                this.setStatus('closed');
                this.rebootTimer = setTimeout(() => {
                    this.down = false;
                    this.active = this.config.motors.map((m) => ({ ...m.pins }));
                    this.motion = { current: 0, target: 0, profile: this.motion.profile };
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

    private pinsDiffer(): boolean {
        return this.config.motors.some(
            (m, i) => JSON.stringify(m.pins) !== JSON.stringify(this.active[i]),
        );
    }

    private tick(): void {
        if (this.down) return;

        if (performance.now() - this.lastCmd > DEADMAN_MS) {
            this.motion.target = 0;
        }

        const ids = this.motion.profile === 2 ? [0, 1] : [this.motion.profile];
        const limits = ids.map((i) => this.config.motors[i].limits);
        const max = Math.min(...limits.map((l) => l.max_speed_usteps_s));
        const accel = Math.min(...limits.map((l) => l.accel_usteps_s2));
        const decel = Math.min(...limits.map((l) => l.decel_usteps_s2));

        const target = Math.max(-max, Math.min(max, this.motion.target));
        let current = this.motion.current;

        const crossing = (current > 0 && target < 0) || (current < 0 && target > 0);
        const aim = crossing ? 0 : target;
        const slowing = aim === 0 || (current > 0 && aim < current) || (current < 0 && aim > current);
        const step = Math.max(1, Math.round((slowing ? decel : accel) / this.taskHz));

        if (current < aim) current = Math.min(aim, current + step);
        else if (current > aim) current = Math.max(aim, current - step);

        this.motion.current = current;
    }
}