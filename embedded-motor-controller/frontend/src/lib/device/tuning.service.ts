import type { DeviceTransport } from './device-transport';

import type {
    CommandParams,
    LimitsPatch,
    MotionProfilePatch,
    TmcPatch,
} from './device.types';

export class TuningService {
    constructor(
        private readonly transport: DeviceTransport,
    ) {}

    // ---- TMC settings -----------------------------------------------------

    getState(motor: number) {
        return this.transport.send('get_state', { motor });
    }

    updateTmc(
        motor: number,
        fields: TmcPatch,
        applyNow = true,
        persist = true,
    ) {
        return this.transport.send('update_tmc', {
            motor,
            fields,
            apply_now: applyNow,
            persist,
        });
    }

    // ---- Motion limits ----------------------------------------------------

    getLimits(motor: number) {
        return this.transport.send('get_limits', { motor });
    }

    setLimits(
        motor: number,
        fields: LimitsPatch,
    ) {
        return this.transport.send('set_limits', {
            motor,
            fields,
        });
    }

    // ---- Motion profile ---------------------------------------------------

    getMotionProfile(motor: number) {
        return this.transport.send('get_motion_profile', { motor });
    }

    setMotionProfile(
        motor: number,
        fields: MotionProfilePatch,
    ) {
        return this.transport.send('set_motion_profile', {
            motor,
            fields,
        });
    }
}