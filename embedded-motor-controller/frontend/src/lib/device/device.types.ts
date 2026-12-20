/**
 * Wire vocabulary for the bench.
 * Field names match config_ws.c exactly, so nothing here needs translating.
 * Pure types — no Svelte, no browser APIs.
 */

export type ConnectionStatus = 'idle' | 'connecting' | 'open' | 'closed' | 'error';

/** Firmware keeps the dead-man window at 600 ms; we refresh well inside it. */
export const DEADMAN_MS = 600;
export const JOG_HEARTBEAT_MS = 150;

/**
 * How often the frontend requests the latest motion state.
 */
export const MOTION_POLL_INTERVAL_MS = 110;

export const BACKEND = {
    STEPDIR: 0,
    UART: 1,
} as const;

export type BackendCode = (typeof BACKEND)[keyof typeof BACKEND];

export type MotorScope = 'm1' | 'm2' | 'both' | 'cycle';

export interface TmcSettings {
    run_current_ma: number;
    hold_current_ma: number;
    hold_delay: number;
    microsteps: number;
    stealthchop: boolean;
    tpwmthrs: number;
    dir_invert: boolean;

    // ---- TMC2209 capabilities not yet exposed by config_ws.c ----
    // TODO(firmware): add each to tmc_settings_t, the validator, the apply
    // path, and the update_tmc / get_config JSON. Until then these are
    // absent from the wire and the UI shows them as disabled TODOs.

    /** TCOOLTHRS — stallGuard / coolStep lower velocity threshold, µsteps/s. */
    tcoolthrs?: number;
    /** SGTHRS — stallGuard sensitivity threshold, 0-255. */
    sgthrs?: number;
    /** CHOPCONF.intpol — interpolate microsteps to 256 for smoother motion. */
    intpol?: boolean;
    /** CHOPCONF.vsense — high-sensitivity current sense for low currents. */
    vsense?: boolean;
    /** CHOPCONF.tbl — comparator blank time selector, 0-3. */
    tbl?: number;
    /** CHOPCONF.toff — off time / chopper enable, 0-15. */
    toff?: number;
    /** TPOWERDOWN — delay before dropping to hold current, ~ms. */
    tpowerdown?: number;
}

export interface MotionLimits {
    max_speed_usteps_s: number;
    accel_usteps_s2: number;
    min_speed_usteps_s: number;
    decel_usteps_s2: number;
}

export interface MotorPins {
    uart_port: number;
    tx_gpio: number;
    rx_gpio: number;
    en_gpio: number;
    step_gpio: number;
    dir_gpio: number;
    baud_rate: number;
    node_address: number;
    r_sense_mohm: number;
    backend: BackendCode;
}

export interface MotorMechanics {
    full_steps_per_rev: number;
    gear_ratio: number;
}

export interface MotorConfig {
    index: number;
    tmc: TmcSettings;
    limits: MotionLimits;
    pins: MotorPins;
    mechanics: MotorMechanics;
}

export interface MotorConfigSet {
    schema_version: number;
    revision: number;
    count: number;
    motors: MotorConfig[];
}

export interface DeviceMotion {
    /** Ramped speed the firmware is actually applying, µsteps/s. */
    current: number;
    target: number;
    /** 0 = M1, 1 = M2, 2 = BOTH */
    profile: number;
}

export interface DeviceStateReport {
    effective: TmcSettings;
    verified_fields: number;
    shadowed_fields: number;
}

export interface PinsReport {
    motor: number;
    desired: MotorPins;
    active?: MotorPins;
    reboot_required: boolean;
}

export interface LimitsReport {
    motor: number;
    limits: MotionLimits;
}

export interface JogInfo {
    max_speed: number;
    task_rate_hz: number;
}

export interface MutationResult {
    new_revision: number;
    reboot_required?: boolean;
}

export type DeviceInfo = Record<string, string | number>;

/** Partial payloads accepted by the firmware's field-mask updates. */
export type TmcPatch = Partial<TmcSettings>;
export type LimitsPatch = Partial<MotionLimits>;
export type PinsPatch = Partial<MotorPins> & Partial<MotorMechanics>;

/**
 * Command catalogue. Adding a firmware command means adding one entry here;
 * the transport and service pick up the types automatically.
 */
export interface DeviceCommands {
    get_config: {
        params: void;
        result: { config: MotorConfigSet; reboot_required: boolean };
    };
    get_state: {
        params: { motor: number };
        result: { state: DeviceStateReport };
    };
    get_pins: {
        params: { motor: number };
        result: PinsReport;
    };
    get_limits: {
        params: { motor: number };
        result: LimitsReport;
    };
    get_motion: {
        params: void;
        result: { motion: DeviceMotion };
    };
    jog_info: {
        params: void;
        result: JogInfo;
    };
    get_info: {
        params: void;
        result: { info: DeviceInfo };
    };

    update_tmc: {
        params: {
            motor: number;
            fields: TmcPatch;
            apply_now?: boolean;
            persist?: boolean;
        };
        result: MutationResult;
    };
    set_limits: {
        params: { motor: number; fields: LimitsPatch };
        result: MutationResult;
    };
    set_pins: {
        params: { motor: number; fields: PinsPatch };
        result: MutationResult;
    };
    set_backend: {
        params: { motor: number; backend: 'uart' | 'stepdir' };
        result: MutationResult;
    };

    set_profile: {
        params: { profile: MotorScope };
        result: void;
    };
    jog: {
        params: { speed: number };
        result: void;
    };
    jog_stop: {
        params: void;
        result: void;
    };
    commit: {
        params: void;
        result: void;
    };
    reset: {
        params: void;
        result: void;
    };
    reboot: {
        params: void;
        result: void;
    };
}

export type CommandName = keyof DeviceCommands;
export type CommandParams<K extends CommandName> = DeviceCommands[K]['params'];
export type CommandResult<K extends CommandName> = DeviceCommands[K]['result'];