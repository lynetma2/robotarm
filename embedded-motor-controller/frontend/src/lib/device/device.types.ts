export type ConnectionStatus =
    | 'idle'
    | 'connecting'
    | 'open'
    | 'closed'
    | 'error';

/**
 * Firmware stops an active jog if it does not receive a heartbeat
 * within this window.
 */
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

export type BackendCode =
    (typeof BACKEND)[keyof typeof BACKEND];

/**
 * Physical motor selection.
 *
 * 'cycle' is deliberately excluded. Cycling is a UI selection
 * behaviour, not a physical motor selection.
 */
export type MotorId = 'm1' | 'm2';
export type MotorSelection = MotorId | 'both';

/**
 * Use this only in UI components that support cycling.
 */
export type MotorScope = MotorSelection | 'cycle';

export type Direction = -1 | 1;

/**
 * Physical motion limits, expressed in angular units.
 *
 * These are safety/operational limits enforced by firmware.
 */
export interface MotionLimits {
    max_speed_deg_s: number;
    min_speed_deg_s: number;
}

/**
 * Normal motion behaviour for one motor.
 *
 * Firmware uses this profile when executing jog and
 * positioning commands.
 */
export interface MotionProfile {
    max_speed_deg_s: number;
    acceleration_deg_s2: number;
    deceleration_deg_s2: number;
}

/**
 * Configuration for the motion behaviour of one motor.
 */
export interface MotorMotionConfig {
    limits: MotionLimits;
    profile: MotionProfile;
}

export interface TmcSettings {
    run_current_ma: number;
    hold_current_ma: number;
    hold_delay: number;
    microsteps: number;
    stealthchop: boolean;
    tpwmthrs: number;
    dir_invert: boolean;

    // ---- TMC2209 capabilities not yet exposed by config_ws.c ----

    /** TCOOLTHRS — stallGuard / coolStep lower velocity threshold, µsteps/s. */
    tcoolthrs?: number;

    /** SGTHRS — stallGuard sensitivity threshold, 0-255. */
    sgthrs?: number;

    /** CHOPCONF.intpol — interpolate microsteps to 256. */
    intpol?: boolean;

    /** CHOPCONF.vsense — high-sensitivity current sense. */
    vsense?: boolean;

    /** CHOPCONF.tbl — comparator blank time selector, 0-3. */
    tbl?: number;

    /** CHOPCONF.toff — off time / chopper enable, 0-15. */
    toff?: number;

    /** TPOWERDOWN — delay before dropping to hold current, ms. */
    tpowerdown?: number;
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
    profile: MotionProfile;
    pins: MotorPins;
    mechanics: MotorMechanics;
}

export interface MotorConfigSet {
    schema_version: number;
    revision: number;
    count: number;
    motors: MotorConfig[];
}

/**
 * Actual feedback reported by one motor.
 *
 * Velocity is signed:
 * positive = positive direction
 * negative = negative direction
 */
export interface MotorMotionFeedback {
    angle_deg: number;
    velocity_deg_s: number;
    moving: boolean;
}

export interface MotionFeedback {
    m1: MotorMotionFeedback;
    m2: MotorMotionFeedback;
}

/**
 * Optional device-level motion information.
 *
 * This can be extended later with active command IDs,
 * motion completion status, or fault information.
 */
export interface DeviceMotion {
    motors: MotionFeedback;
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

export interface MotionProfileReport {
    motor: number;
    profile: MotionProfile;
}

export interface MutationResult {
    new_revision: number;
    reboot_required?: boolean;
}

export type DeviceInfo = Record<string, string | number>;

/**
 * Partial payloads accepted by firmware field-mask updates.
 */
export type TmcPatch = Partial<TmcSettings>;
export type LimitsPatch = Partial<MotionLimits>;
export type MotionProfilePatch = Partial<MotionProfile>;
export type PinsPatch =
    & Partial<MotorPins>
    & Partial<MotorMechanics>;

/**
 * Command catalogue.
 *
 * This is the single source of truth for firmware wire command
 * names, parameter types, and result types.
 */
export interface DeviceCommands {
    // ---- Reads ------------------------------------------------------------

    get_config: {
        params: void;
        result: {
            config: MotorConfigSet;
            reboot_required: boolean;
        };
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

    get_motion_profile: {
        params: { motor: number };
        result: MotionProfileReport;
    };

    get_motion: {
        params: void;
        result: { motion: DeviceMotion };
    };

    get_info: {
        params: void;
        result: { info: DeviceInfo };
    };

    // ---- Configuration ----------------------------------------------------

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
        params: {
            motor: number;
            fields: LimitsPatch;
        };
        result: MutationResult;
    };

    set_motion_profile: {
        params: {
            motor: number;
            fields: MotionProfilePatch;
        };
        result: MutationResult;
    };

    set_pins: {
        params: {
            motor: number;
            fields: PinsPatch;
        };
        result: MutationResult;
    };

    set_backend: {
        params: {
            motor: number;
            backend: 'uart' | 'stepdir';
        };
        result: MutationResult;
    };

    // ---- Motion -----------------------------------------------------------

    /**
     * Start or refresh a jog.
     *
     * Firmware uses the selected motor's configured motion profile
     * to determine jog speed, acceleration, and deceleration.
     *
     * Repeated calls act as the jog heartbeat.
     */
    jog: {
        params: {
            motors: MotorSelection;
            direction: Direction;
        };
        result: void;
    };

    /**
     * Request a controlled stop using configured deceleration.
     *
     * Omitting motors stops all motors.
     */
    stop: {
        params: {
            motors?: MotorSelection;
        };
        result: void;
    };

    /**
     * Move to an absolute angular position.
     */
    move_to: {
        params: {
            motors: MotorSelection;
            angle_deg: number;
        };
        result: void;
    };

    /**
     * Move by a relative angular distance.
     */
    move_by: {
        params: {
            motors: MotorSelection;
            angle_deg: number;
        };
        result: void;
    };

    /**
     * Set the current position reference to zero.
     * This does not physically move or home the motor.
     */
    set_zero: {
        params: {
            motors?: MotorSelection;
        };
        result: void;
    };

    /**
     * Emergency stop, if supported by the hardware.
     * This is intentionally separate from a controlled stop.
     */
    emergency_stop: {
        params: {
            motors?: MotorSelection;
        };
        result: void;
    };

    // ---- Device management -----------------------------------------------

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

export type CommandParams<K extends CommandName> =
    DeviceCommands[K]['params'];

export type CommandResult<K extends CommandName> =
    DeviceCommands[K]['result'];