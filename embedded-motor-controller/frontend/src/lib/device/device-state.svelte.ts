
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

class DeviceState {
    status = $state<ConnectionStatus>('idle');

    config = $state<MotorConfigSet | null>(null);

    activePins = $state<(MotorPins | null)[]>([null, null]);

    motion = $state<DeviceMotion>({
        current: 0,
        target: 0,
        profile: 0,
    });

    info = $state<DeviceInfo | null>(null);

    maxSpeedUsteps = $state(20000);
    taskRateHz = $state(100);

    rebootRequired = $state(false);
    rebooting = $state(false);

    syncing = $state(false);
    ready = $state(false);

    lastError = $state<string | null>(null);

    traffic = $state<TrafficLine[]>([]);

    readonly connected = $derived(this.status === 'open');

    motor(index: number) {
        return this.config?.motors[index] ?? null;
    }

    pushTraffic(direction: 'out' | 'in', text: string) {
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
