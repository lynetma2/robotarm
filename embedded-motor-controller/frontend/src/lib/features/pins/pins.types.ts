import type { MotorMechanics, MotorPins } from '$lib/device/device.types';

/** Pins and mechanics flattened into one editable, all-numeric record. */
export type PinDraft = Omit<MotorPins, 'backend'> & { backend: number } & MotorMechanics;

export interface PinFieldDef {
    key: keyof PinDraft;
    label: string;
    step?: string;
}

export const PIN_FIELDS: PinFieldDef[] = [
    { key: 'tx_gpio', label: 'TX' },
    { key: 'rx_gpio', label: 'RX' },
    { key: 'en_gpio', label: 'EN' },
    { key: 'step_gpio', label: 'STEP' },
    { key: 'dir_gpio', label: 'DIR' },
    { key: 'uart_port', label: 'UART port' },
    { key: 'baud_rate', label: 'Baud', step: '100' },
    { key: 'node_address', label: 'Node' },
    { key: 'r_sense_mohm', label: 'R sense (mΩ)' },
];

export const MECH_FIELDS: PinFieldDef[] = [
    { key: 'full_steps_per_rev', label: 'Steps / rev' },
    { key: 'gear_ratio', label: 'Gear ratio', step: '0.01' },
];

export const BACKEND_OPTIONS = [
    { value: 0, label: 'STEP/DIR' },
    { value: 1, label: 'UART' },
] as const;