import type { MotionLimits, TmcSettings } from '$lib/device/device.types';

export interface TuningDraft {
    limits: MotionLimits;
    tmc: TmcSettings;
}

export type LimitKey = keyof MotionLimits;
export type TmcKey = keyof TmcSettings;

export interface TuningFieldDef<K extends string = string> {
    key: K;
    label: string;
    unit?: string;
    step?: string;
    kind?: 'number' | 'toggle';
    /** Register the firmware must implement before this field goes live. */
    todo?: string;
}

export const LIMIT_FIELDS: TuningFieldDef<LimitKey>[] = [
    { key: 'max_speed_usteps_s', label: 'Max speed', unit: 'µsteps/s' },
    { key: 'accel_usteps_s2', label: 'Accel', unit: 'µsteps/s²' },
    { key: 'decel_usteps_s2', label: 'Decel', unit: 'µsteps/s²' },
    { key: 'min_speed_usteps_s', label: 'Pot floor', unit: 'µsteps/s' },
];

export const TMC_FIELDS: TuningFieldDef<TmcKey>[] = [
    { key: 'run_current_ma', label: 'Run current', unit: 'mA', step: '10' },
    { key: 'hold_current_ma', label: 'Hold current', unit: 'mA', step: '10' },
    { key: 'hold_delay', label: 'Hold delay', step: '1' },
    { key: 'tpwmthrs', label: 'StealthChop ceiling', unit: 'µsteps/s' },
    { key: 'stealthchop', label: 'StealthChop', kind: 'toggle' },
    { key: 'dir_invert', label: 'Invert direction', kind: 'toggle' },
];

/** Tracked for change detection; microsteps is edited via a Select. */
export const TMC_TRACKED_KEYS: TmcKey[] = [
    'microsteps',
    'run_current_ma',
    'hold_current_ma',
    'hold_delay',
    'tpwmthrs',
    'stealthchop',
    'dir_invert',
];

export const MICROSTEP_OPTIONS = [1, 2, 4, 8, 16, 32, 64, 128, 256];

/** Visible but disabled until the firmware implements them. */
export const TODO_TMC_FIELDS: TuningFieldDef<TmcKey>[] = [
    { key: 'tcoolthrs', label: 'StallGuard floor', unit: 'µsteps/s', todo: 'TCOOLTHRS' },
    { key: 'sgthrs', label: 'StallGuard sensitivity', step: '1', todo: 'SGTHRS' },
];

export const ADVANCED_TMC_FIELDS: TuningFieldDef<TmcKey>[] = [
    { key: 'intpol', label: 'Interpolate to 256', kind: 'toggle', todo: 'CHOPCONF.intpol' },
    { key: 'vsense', label: 'High-sense current', kind: 'toggle', todo: 'CHOPCONF.vsense' },
    { key: 'tbl', label: 'Blank time', step: '1', todo: 'CHOPCONF.tbl' },
    { key: 'toff', label: 'Off time', step: '1', todo: 'CHOPCONF.toff' },
    { key: 'tpowerdown', label: 'Power-down delay', step: '1', todo: 'TPOWERDOWN' },
];