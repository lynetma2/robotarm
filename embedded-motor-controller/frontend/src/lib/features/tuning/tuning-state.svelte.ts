import { toast } from 'svelte-sonner';

import { deviceState } from '$lib/device/device-state.svelte';
import { deviceService, refreshDevice } from '$lib/device/device-runtime';
import { DeviceError } from '$lib/device/device-transport';
import type { LimitsPatch, TmcPatch } from '$lib/device/device.types';

import {
    LIMIT_FIELDS,
    TMC_TRACKED_KEYS,
    type LimitKey,
    type TmcKey,
    type TuningDraft,
} from './tuning.types';

function snapshot(index: number): TuningDraft | null {
    const motor = deviceState.motor(index);
    if (!motor) return null;

    return { limits: { ...motor.limits }, tmc: { ...motor.tmc } };
}

class TuningState {
    /** Un-applied edits, keyed by motor index. Absent means "same as device". */
    drafts = $state<Record<number, TuningDraft>>({});

    draft(index: number): TuningDraft | null {
        return this.drafts[index] ?? snapshot(index);
    }

    setLimit(index: number, key: LimitKey, value: number): void {
        const motor = deviceState.motor(index);
        if (!motor || !Number.isFinite(value)) return;

        if (!this.drafts[index]) this.drafts[index] = snapshot(index)!;
        this.drafts[index].limits[key] = value;
    }

    setTmc(index: number, key: TmcKey, value: number | boolean): void {
        const motor = deviceState.motor(index);
        if (!motor) return;

        if (!this.drafts[index]) this.drafts[index] = snapshot(index)!;

        (this.drafts[index].tmc as unknown as Record<string, number | boolean>)[key] = value;
    }

    isLimitChanged(index: number, key: LimitKey): boolean {
        const draft = this.draft(index);
        const want = snapshot(index);
        return !!draft && !!want && draft.limits[key] !== want.limits[key];
    }

    isTmcChanged(index: number, key: TmcKey): boolean {
        const draft = this.draft(index);
        const want = snapshot(index);
        return !!draft && !!want && draft.tmc[key] !== want.tmc[key];
    }

    changedLimits(index: number): LimitKey[] {
        return LIMIT_FIELDS.map((f) => f.key).filter((k) => this.isLimitChanged(index, k));
    }

    changedTmc(index: number): TmcKey[] {
        return TMC_TRACKED_KEYS.filter((k) => this.isTmcChanged(index, k));
    }

    isDirty(index: number): boolean {
        return this.changedLimits(index).length > 0 || this.changedTmc(index).length > 0;
    }

    reset(index: number): void {
        delete this.drafts[index];
    }

    async apply(index: number): Promise<void> {
        const limitKeys = this.changedLimits(index);
        const tmcKeys = this.changedTmc(index);
        if (!limitKeys.length && !tmcKeys.length) return;

        const draft = this.drafts[index];
        if (!draft) return;

        try {
            if (limitKeys.length) {
                const limits: LimitsPatch = {};
                for (const key of limitKeys) limits[key] = draft.limits[key];
                await deviceService().setLimits(index, limits);
            }

            if (tmcKeys.length) {
                const tmc: TmcPatch = {};
                for (const key of tmcKeys) {
                    const val = draft.tmc[key];
                    if (val !== undefined) {
                        (tmc as unknown as Record<string, number | boolean>)[key] = val;
                    }
                }
                await deviceService().updateTmc(index, tmc, true, true);
            }

            toast.success('Applied');
            this.reset(index);
            await refreshDevice();
        } catch (error) {
            const detail =
                error instanceof DeviceError && error.rejectedFields
                    ? `${error.message} (mask 0x${error.rejectedFields.toString(16)})`
                    : error instanceof DeviceError
                        ? error.message
                        : String(error);

            toast.error(`Rejected: ${detail} — driver writes need an idle motor`);
        }
    }
}

export const tuningState = new TuningState();