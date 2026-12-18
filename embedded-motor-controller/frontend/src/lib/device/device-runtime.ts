
import { DeviceService } from './device-service';
import type { DeviceTransport } from './device-transport';
import { WebSocketTransport } from './transports/websocket-transport';
import { MOTION_POLL_INTERVAL_MS } from './device.types';
import { deviceState } from './device-state.svelte';

// Infrastructure instances
let transport: DeviceTransport | null = null;
let service: DeviceService | null = null;

// Lifecycle resources
let motionTimer: ReturnType<typeof setInterval> | null = null;
let unsubscribe: (() => void) | null = null;

// Async operation protection
let generation = 0;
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
    const currentGeneration = generation;

    const isCurrent = () =>
        currentGeneration === generation &&
        service === api;

    deviceState.syncing = true;
    deviceState.ready = false;

    try {
        const { config, reboot_required } = await api.getConfig();

        if (!isCurrent()) return;

        deviceState.config = config;
        deviceState.rebootRequired = reboot_required;

        const jogInfo = await api.getJogInfo();

        if (!isCurrent()) return;

        deviceState.maxSpeedUsteps = jogInfo.max_speed;
        deviceState.taskRateHz = jogInfo.task_rate_hz;

        const pinReports = await Promise.all(
            config.motors.map((motor) =>
                api.getPins(motor.index),
            ),
        );

        if (!isCurrent()) return;

        config.motors.forEach((motor, index) => {
            deviceState.activePins[motor.index] =
                pinReports[index].active ?? null;
        });

        const info = await api.getInfo();

        if (!isCurrent()) return;

        deviceState.info = info;
        deviceState.lastError = null;
        deviceState.ready = true;
    } catch (error) {
        if (!isCurrent()) return;

        deviceState.ready = false;

        deviceState.lastError =
            error instanceof Error
                ? error.message
                : String(error);
    } finally {
        if (isCurrent()) {
            deviceState.syncing = false;
        }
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

    // Begin a new lifecycle.
    generation++;
    const currentGeneration = generation;

    motionInFlight = false;

    transport = adapter ?? new WebSocketTransport();
    service = new DeviceService(transport);

    const activeTransport = transport;
    const activeService = service;

    unsubscribe = transport.subscribe((event) => {
        // Ignore events from an old lifecycle.
        if (
            generation !== currentGeneration ||
            transport !== activeTransport
        ) {
            return;
        }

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

        // A disconnected device is no longer ready.
        if (event.status !== 'open') {
            deviceState.ready = false;
            deviceState.syncing = false;
        }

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
        if (
            generation !== currentGeneration ||
            transport !== activeTransport ||
            service !== activeService ||
            !deviceState.connected ||
            motionInFlight
        ) {
            return;
        }

        motionInFlight = true;

        activeService
            .getMotion()
            .then(({ motion }) => {
                if (
                    generation !== currentGeneration ||
                    service !== activeService
                ) {
                    return;
                }

                deviceState.motion = motion;
            })
            .catch(() => {
                // A failed poll is retried on the next interval.
            })
            .finally(() => {
                if (generation === currentGeneration) {
                    motionInFlight = false;
                }
            });
    }, MOTION_POLL_INTERVAL_MS);

    // Start the actual connection.
    transport.connect();
}

/**
 * Stops polling, removes subscriptions and closes the connection.
 */
export function closeDevice(): void {
    // Invalidate all outstanding asynchronous operations.
    generation++;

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
    deviceState.ready = false;
    deviceState.syncing = false;
}

/**
 * Stops motion and reboots the device.
 *
 * The rebooting flag is cleared when the device reconnects.
 */
export async function rebootDevice(): Promise<void> {
    const api = deviceService();
    const currentGeneration = generation;

    try {
        await api.stopJog();

        if (
            generation !== currentGeneration ||
            service !== api
        ) {
            return;
        }

        deviceState.rebooting = true;

        await api.reboot();
    } catch (error) {
        if (
            generation !== currentGeneration ||
            service !== api
        ) {
            return;
        }

        deviceState.rebooting = false;

        deviceState.lastError =
            error instanceof Error
                ? error.message
                : String(error);
    }
}
