import type { DeviceTransport } from './device-transport';
import { DeviceError } from './device-transport';

import type { DeviceInfo } from './device.types';

export class DeviceService {
    constructor(
        private readonly transport: DeviceTransport,
    ) {}

    // ---- Device information ----------------------------------------------

    getConfig() {
        return this.transport.send('get_config');
    }

    async getInfo(): Promise<DeviceInfo | null> {
        try {
            const { info } = await this.transport.send('get_info');
            return info;
        } catch (error) {
            if (
                error instanceof DeviceError &&
                error.code === 'unknown_cmd'
            ) {
                return null;
            }

            throw error;
        }
    }

    // ---- Configuration lifecycle -----------------------------------------

    commit() {
        return this.transport.send('commit');
    }

    reset() {
        return this.transport.send('reset');
    }

    reboot() {
        return this.transport.send('reboot');
    }
}