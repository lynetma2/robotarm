import type { DeviceTransport } from './device-transport';

import { DeviceService } from './device.service';
import { MotionService } from './motion.service';
import { TuningService } from './tuning.service';
import { PinsService } from './pins.service';

import { WebSocketTransport } from './transports/websocket-transport';
import { deviceState } from './device-state.svelte';

// Infrastructure
let transport: DeviceTransport | null = null;

// Domain services
let deviceApi: DeviceService | null = null;
let motionApi: MotionService | null = null;
let tuningApi: TuningService | null = null;
let pinsApi: PinsService | null = null;

// Lifecycle resources
let unsubscribe: (() => void) | null = null;

// Async operation protection
let generation = 0;

/**
 * Returns the active DeviceService.
 *
 * Handles device information and device-level operations.
 */
export function deviceService(): DeviceService {
    if (!deviceApi) {
        throw new Error(
            'Device not opened — call openDevice() first.',
        );
    }

    return deviceApi;
}

/**
 * Returns the active MotionService.
 *
 * Handles motion commands, heartbeat and feedback polling.
 */
export function motionService(): MotionService {
    if (!motionApi) {
        throw new Error(
            'Device not opened — call openDevice() first.',
        );
    }

    return motionApi;
}

/**
 * Returns the active TuningService.
 *
 * Handles TMC settings, motion limits and motion profiles.
 */
export function tuningService(): TuningService {
    if (!tuningApi) {
        throw new Error(
            'Device not opened — call openDevice() first.',
        );
    }

    return tuningApi;
}

/**
 * Returns the active PinsService.
 *
 * Handles hardware pins and backend configuration.
 */
export function pinsService(): PinsService {
    if (!pinsApi) {
        throw new Error(
            'Device not opened — call openDevice() first.',
        );
    }

    return pinsApi;
}

/**
 * Retrieves the current device configuration and information.
 *
 * Called when the device connects or reconnects.
 */
export async function refreshDevice(): Promise<void> {
    const api = deviceService();
    const pins = pinsService();

    const currentGeneration = generation;

    const isCurrent = () =>
        currentGeneration === generation &&
        deviceApi === api &&
        pinsApi === pins;

    deviceState.syncing = true;
    deviceState.ready = false;

    try {
        // ---- Main configuration --------------------------------------------

        const { config, reboot_required } =
            await api.getConfig();

        if (!isCurrent()) return;

        deviceState.config = config;
        deviceState.rebootRequired = reboot_required;

        // ---- Active pin configuration --------------------------------------

        const pinReports = await Promise.all(
            config.motors.map((motor) =>
                pins.getPins(motor.index),
            ),
        );

        if (!isCurrent()) return;

        config.motors.forEach((motor, index) => {
            deviceState.activePins[motor.index] =
                pinReports[index].active ?? null;
        });

        // ---- Device information --------------------------------------------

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
 * Initializes the device connection and all runtime services.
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

    // Create infrastructure.
    transport = adapter ?? new WebSocketTransport();

    // Create all domain services using the same transport.
    deviceApi = new DeviceService(transport);
    motionApi = new MotionService(transport);
    tuningApi = new TuningService(transport);
    pinsApi = new PinsService(transport);

    const activeTransport = transport;
    const activeMotionService = motionApi;

    // ---- Transport events -------------------------------------------------

    unsubscribe = transport.subscribe((event) => {
        // Ignore events from an old lifecycle.
        if (
            generation !== currentGeneration ||
            transport !== activeTransport
        ) {
            return;
        }

        // Communication log.
        if (event.kind === 'traffic') {
            deviceState.pushTraffic(
                event.direction,
                event.text,
            );

            return;
        }

        // Connection status.
        const previous = deviceState.status;

        deviceState.status = event.status;

        // A disconnected device is no longer ready.
        if (event.status !== 'open') {
            deviceState.ready = false;
            deviceState.syncing = false;

            // Feedback polling should only run while connected.
            activeMotionService.stopMotionPolling();
        }

        // A newly established connection requires synchronization.
        if (
            event.status === 'open' &&
            previous !== 'open'
        ) {
            deviceState.rebooting = false;

            // Start motion feedback polling.
            activeMotionService.startMotionPolling(
                (motion) => {
                    if (
                        generation !== currentGeneration ||
                        motionApi !== activeMotionService
                    ) {
                        return;
                    }

                    deviceState.motion = motion;
                },
                (error) => {
                    if (
                        generation !== currentGeneration ||
                        motionApi !== activeMotionService
                    ) {
                        return;
                    }

                    deviceState.lastError =
                        error instanceof Error
                            ? error.message
                            : String(error);
                },
            );

            void refreshDevice();
        }

        // We deliberately do not attempt to send a stop command here.
        // The firmware dead-man mechanism handles communication loss.
    });

    // Start the actual connection.
    transport.connect();
}

/**
 * Stops polling, removes subscriptions and closes the connection.
 */
export function closeDevice(): void {
    // Invalidate all outstanding asynchronous operations.
    generation++;

    // Stop motion polling and jog heartbeat.
    motionApi?.dispose();

    // Remove event subscription.
    unsubscribe?.();
    unsubscribe = null;

    // Close the transport.
    transport?.disconnect();

    // Release all service instances.
    deviceApi = null;
    motionApi = null;
    tuningApi = null;
    pinsApi = null;
    transport = null;

    // Reset connection-related state.
    deviceState.status = 'idle';
    deviceState.ready = false;
    deviceState.syncing = false;
    deviceState.rebooting = false;
}

/**
 * Stops motion and reboots the device.
 *
 * The rebooting flag is cleared when the device reconnects.
 */
export async function rebootDevice(): Promise<void> {
    const motion = motionService();
    const device = deviceService();

    const currentGeneration = generation;

    try {
        // Request a controlled stop before rebooting.
        await motion.stop();

        if (
            generation !== currentGeneration ||
            deviceApi !== device
        ) {
            return;
        }

        deviceState.rebooting = true;

        await device.reboot();
    } catch (error) {
        if (
            generation !== currentGeneration ||
            deviceApi !== device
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