import type { DeviceTransport } from './device-transport';

import type {
    PinsPatch,
    CommandParams,
} from './device.types';

export class PinsService {
    constructor(
        private readonly transport: DeviceTransport,
    ) {}

    // ---- Pins -------------------------------------------------------------

    getPins(motor: number) {
        return this.transport.send('get_pins', { motor });
    }

    setPins(
        motor: number,
        fields: PinsPatch,
    ) {
        return this.transport.send('set_pins', {
            motor,
            fields,
        });
    }

    // ---- Backend ----------------------------------------------------------

    setBackend(
        motor: number,
        backend: CommandParams<'set_backend'>['backend'],
    ) {
        return this.transport.send('set_backend', {
            motor,
            backend,
        });
    }
}