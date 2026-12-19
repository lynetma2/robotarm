import type { DeviceTransport } from '../device-transport';
import { MockTransport } from './mock-transport';
import { WebSocketTransport } from './websocket-transport';

/**
 * `?mock=1` runs the whole UI against the in-memory bench.
 * Anything else talks to the real device over WebSocket.
 */
export function createTransport(): DeviceTransport {
    const mock = new URLSearchParams(window.location.search).get('mock') === '1';
    return mock ? new MockTransport() : new WebSocketTransport();
}