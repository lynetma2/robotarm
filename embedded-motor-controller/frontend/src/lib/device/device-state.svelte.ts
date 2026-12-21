import type {
    ConnectionStatus,
    DeviceInfo,
    DeviceMotion,
    MotorConfigSet,
    MotorPins,
} from './device.types';

export interface TrafficLine {
    at: number;
    direction: 'out' | 'in';
    text: string;
}

const TRAFFIC_CAP = 300;

function createInitialMotion(): DeviceMotion {
    return {
        motors: {
            m1: {
                angle_deg: 0,
                velocity_deg_s: 0,
                moving: false,
            },
            m2: {
                angle_deg: 0,
                velocity_deg_s: 0,
                moving: false,
            },
        },
    };
}

class DeviceState {
    status = $state<ConnectionStatus>('idle');

    config = $state<MotorConfigSet | null>(null);

    activePins = $state<(MotorPins | null)[]>([
        null,
        null,
    ]);

    motion = $state<DeviceMotion>(
        createInitialMotion(),
    );

    info = $state<DeviceInfo | null>(null);

    rebootRequired = $state(false);
    rebooting = $state(false);

    syncing = $state(false);
    ready = $state(false);

    lastError = $state<string | null>(null);

    traffic = $state<TrafficLine[]>([]);

    readonly connected = $derived(
        this.status === 'open',
    );

    motor(index: number) {
        return this.config?.motors[index] ?? null;
    }

    pushTraffic(
        direction: 'out' | 'in',
        text: string,
    ) {
        this.traffic.push({
            at: Date.now(),
            direction,
            text,
        });

        if (this.traffic.length > TRAFFIC_CAP) {
            this.traffic.splice(
                0,
                this.traffic.length - TRAFFIC_CAP,
            );
        }
    }

    clearTraffic() {
        this.traffic = [];
    }
}

export const deviceState = new DeviceState();