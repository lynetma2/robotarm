
import { DeviceService } from './device-service';
import type { DeviceTransport } from './device-transport';
import { WebSocketTransport } from './transports/websocket-transport';

import { deviceState } from './device-state.svelte';

// Infrastructure instances
let transport: DeviceTransport | null = null;
let service: DeviceService | null = null;

// Lifecycle resources
let motionTimer: ReturnType<typeof setInterval> | null = null;
let unsubscribe: (() => void) | null = null;

// Polling protection
let motionInFlight = false;

/**
 * Returns the active DeviceService.
 *
 * Features can use this to execute device commands.
 */
export function deviceService(): DeviceService {
    if (!service) {
        throw new Error(
            'Device not opened — call openDevice() first.',
        );
    }

    return service;
}

/**
 * Retrieves the current device configuration and information.
 *
 * Called when the device connects or reconnects.
 */
export async function refreshDevice(): Promise<void> {
    const api = deviceService();

    try {
        const { config, reboot_required } = await api.getConfig();

        deviceState.config = config;
        deviceState.rebootRequired = reboot_required;

        const jogInfo = await api.getJogInfo();

        deviceState.maxSpeedUsteps = jogInfo.max_speed;
        deviceState.taskRateHz = jogInfo.task_rate_hz;

        await Promise.all(
            config.motors.map(async (motor) => {
                const report = await api.getPins(motor.index);

                deviceState.activePins[motor.index] =
                    report.active ?? null;
            }),
        );

        deviceState.info = await api.getInfo();

        deviceState.lastError = null;
    } catch (error) {
        deviceState.lastError =
            error instanceof Error
                ? error.message
                : String(error);
    }
}

/**
 * Initializes the device connection and all runtime subscriptions.
 *
 * An optional transport can be supplied for testing.
 */
export function openDevice(
    adapter?: DeviceTransport,
): void {
    // Prevent multiple connections and duplicate subscriptions.
    if (transport) return;

    transport = adapter ?? new WebSocketTransport();
    service = new DeviceService(transport);

    unsubscribe = transport.subscribe((event) => {
        // Communication log
        if (event.kind === 'traffic') {
            deviceState.pushTraffic(
                event.direction,
                event.text,
            );

            return;
        }

        // Connection status
        const previous = deviceState.status;

        deviceState.status = event.status;

        // A newly established connection requires synchronization.
        if (
            event.status === 'open' &&
            previous !== 'open'
        ) {
            deviceState.rebooting = false;
            void refreshDevice();
        }

        // We deliberately do not attempt to send stopJog() here.
        // The firmware dead-man mechanism handles communication loss.
    });

    // Start motion polling.
    motionTimer = setInterval(() => {
        if (!deviceState.connected || motionInFlight) {
            return;
        }

        motionInFlight = true;

        deviceService()
            .getMotion()
            .then(({ motion }) => {
                deviceState.motion = motion;
            })
            .catch(() => {
                // A failed poll is retried on the next interval.
            })
            .finally(() => {
                motionInFlight = false;
            });
    }, MOTION_POLL_MS);

    // Start the actual connection.
    transport.connect();
}

/**
 * Stops polling, removes subscriptions and closes the connection.
 */
export function closeDevice(): void {
    if (motionTimer) {
        clearInterval(motionTimer);
        motionTimer = null;
    }

    // Remove event subscription.
    unsubscribe?.();
    unsubscribe = null;

    // Dispose the service and close the transport.
    service?.dispose();
    transport?.disconnect();

    service = null;
    transport = null;

    motionInFlight = false;

    deviceState.status = 'idle';
}

/**
 * Stops motion and reboots the device.
 *
 * The rebooting flag is cleared when the device reconnects.
 */
export async function rebootDevice(): Promise<void> {
    const api = deviceService();

    try {
        await api.stopJog();

        deviceState.rebooting = true;

        await api.reboot();
    } catch (error) {
        deviceState.rebooting = false;

        deviceState.lastError =
            error instanceof Error
                ? error.message
                : String(error);
    }
}
