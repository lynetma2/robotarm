import { toast } from 'svelte-sonner';

import { deviceState } from '$lib/device/device-state.svelte';
import { deviceService, refreshDevice } from '$lib/device/device-runtime';
import { DeviceError } from '$lib/device/device-transport';
import type { MotorConfig } from '$lib/device/device.types';

import type { PinDraft } from './pins.types';

function flatten(motor: MotorConfig): PinDraft {
    return { ...motor.pins, ...motor.mechanics };
}

class PinsState {
    /** Un-staged edits, keyed by motor index. Absent means "same as device". */
    drafts = $state<Record<number, PinDraft>>({});

    desired(index: number): PinDraft | null {
        const motor = deviceState.motor(index);
        return motor ? flatten(motor) : null;
    }

    draft(index: number): PinDraft | null {
        return this.drafts[index] ?? this.desired(index);
    }

    isChanged(index: number, key: keyof PinDraft): boolean {
        const draft = this.draft(index);
        const want = this.desired(index);
        return !!draft && !!want && draft[key] !== want[key];
    }

    changedKeys(index: number): (keyof PinDraft)[] {
        const want = this.desired(index);
        if (!want) return [];

        return (Object.keys(want) as (keyof PinDraft)[])
            .filter((key) => this.isChanged(index, key));
    }

    isDirty(index: number): boolean {
        return this.changedKeys(index).length > 0;
    }

    setField(index: number, key: keyof PinDraft, value: number): void {
        const motor = deviceState.motor(index);
        if (!motor || !Number.isFinite(value)) return;

        if (!this.drafts[index]) this.drafts[index] = flatten(motor);
        this.drafts[index][key] = value;
    }

    reset(index: number): void {
        delete this.drafts[index];
    }

    async stage(index: number): Promise<void> {
        const keys = this.changedKeys(index);
        if (!keys.length) return;

        const draft = this.drafts[index];
        const fields: Record<string, number> = {};
        for (const key of keys) fields[key] = draft[key];

        try {
            await deviceService().setPins(index, fields);

            toast.success('Staged — reboot to apply');
            this.reset(index);
            await refreshDevice();
        } catch (error) {
            const detail =
                error instanceof DeviceError && error.rejectedFields
                    ? `${error.message} (mask 0x${error.rejectedFields.toString(16)})`
                    : error instanceof DeviceError
                        ? error.message
                        : String(error);

            toast.error(`Rejected: ${detail}`);
        }
    }
}

export const pinsState = new PinsState();