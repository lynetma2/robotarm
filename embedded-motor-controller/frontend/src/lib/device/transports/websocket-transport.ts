
import {
    DeviceError,
    type DeviceTransport,
    type TransportEvent,
    type TransportListener,
} from '../device-transport';

import type {
    CommandName,
    CommandParams,
    CommandResult,
    ConnectionStatus,
} from '../device.types';

export interface WebSocketTransportOptions {
    /** Defaults to the host that served the page. */
    url?: string;
    reconnectDelayMs?: number;
    requestTimeoutMs?: number;
}

interface Pending {
    resolve: (value: unknown) => void;
    reject: (error: Error) => void;
    timer: ReturnType<typeof setTimeout>;
}

export class WebSocketTransport implements DeviceTransport {
    private socket: WebSocket | null = null;
    private listeners = new Set<TransportListener>();
    private pending = new Map<number, Pending>();

    private nextId = 0;
    private currentStatus: ConnectionStatus = 'idle';
    private wanted = false;
    private reconnectTimer: ReturnType<typeof setTimeout> | null = null;

    private readonly url: string;
    private readonly reconnectDelayMs: number;
    private readonly requestTimeoutMs: number;

    constructor(options: WebSocketTransportOptions = {}) {
        const protocol =
            location.protocol === 'https:' ? 'wss:' : 'ws:';

        this.url =
            options.url ?? `${protocol}//${location.host}/ws`;

        this.reconnectDelayMs = options.reconnectDelayMs ?? 1500;
        this.requestTimeoutMs = options.requestTimeoutMs ?? 4000;
    }

    get status(): ConnectionStatus {
        return this.currentStatus;
    }

    connect(): void {
        this.wanted = true;
        this.open();
    }

    disconnect(): void {
        this.wanted = false;
        this.clearReconnect();

        const socket = this.socket;
        this.socket = null;

        this.failAllPending(
            new DeviceError('Connection closed', 'offline'),
        );

        socket?.close();

        this.setStatus('closed');
    }

    subscribe(listener: TransportListener): () => void {
        this.listeners.add(listener);

        listener({
            kind: 'status',
            status: this.currentStatus,
        });

        return () => this.listeners.delete(listener);
    }

    send<K extends CommandName>(
        command: K,
        ...args: CommandParams<K> extends void
            ? []
            : [params: CommandParams<K>]
    ): Promise<CommandResult<K>> {
        const params = args[0];
        const socket = this.socket;

        if (!socket || socket.readyState !== WebSocket.OPEN) {
            return Promise.reject(
                new DeviceError('Not connected', 'offline'),
            );
        }

        const id = ++this.nextId;

        const frame = JSON.stringify(
            params === undefined
                ? { cmd: command, id }
                : { cmd: command, id, ...params },
        );

        return new Promise<CommandResult<K>>((resolve, reject) => {
            const timer = setTimeout(() => {
                this.pending.delete(id);

                reject(
                    new DeviceError(
                        `Timed out: ${command}`,
                        'timeout',
                    ),
                );
            }, this.requestTimeoutMs);

            this.pending.set(id, {
                resolve: (value) => resolve(value as CommandResult<K>),
                reject,
                timer,
            });

            try {
                this.emit({
                    kind: 'traffic',
                    direction: 'out',
                    text: frame,
                });

                socket.send(frame);
            } catch (error) {
                this.pending.delete(id);
                clearTimeout(timer);

                reject(
                    error instanceof Error
                        ? error
                        : new DeviceError(
                            'Failed to send command',
                            'send_error',
                        ),
                );
            }
        });
    }

    // ---- internals -------------------------------------------------------

    private open(): void {
        if (!this.wanted) return;

        // Don't create another socket while one is connecting or open.
        if (
            this.socket &&
            (
                this.socket.readyState === WebSocket.CONNECTING ||
                this.socket.readyState === WebSocket.OPEN
            )
        ) {
            return;
        }

        this.setStatus('connecting');

        let socket: WebSocket;

        try {
            socket = new WebSocket(this.url);
        } catch {
            this.setStatus('error');
            this.scheduleReconnect();
            return;
        }

        this.socket = socket;

        socket.onopen = () => {
            if (this.socket !== socket) return;

            this.setStatus('open');
        };

        socket.onmessage = (event) => {
            if (this.socket !== socket) return;

            this.receive(String(event.data));
        };

        socket.onerror = () => {
            if (this.socket !== socket) return;

            this.setStatus('error');
        };

        socket.onclose = () => {
            this.handleClose(socket);
        };
    }

    private receive(text: string): void {
        let reply: Record<string, unknown>;

        try {
            reply = JSON.parse(text);
        } catch {
            this.emit({
                kind: 'traffic',
                direction: 'in',
                text: '(malformed frame)',
            });

            return;
        }

        // Motion polls are noisy; keep them out of the console panel.
        if (!('motion' in reply)) {
            this.emit({
                kind: 'traffic',
                direction: 'in',
                text,
            });
        }

        const id =
            typeof reply.id === 'number' ? reply.id : null;

        if (id === null) return;

        const entry = this.pending.get(id);
        if (!entry) return;

        this.pending.delete(id);
        clearTimeout(entry.timer);

        if (reply.ok === false) {
            entry.reject(
                new DeviceError(
                    String(reply.error ?? 'Command failed'),
                    String(reply.error ?? 'unknown'),
                    Number(reply.rejected_fields ?? 0),
                ),
            );

            return;
        }

        const {
            id: _id,
            ok: _ok,
            ...payload
        } = reply;

        entry.resolve(payload);
    }

    private handleClose(socket: WebSocket): void {
        // Ignore events from sockets that are no longer active.
        if (this.socket !== socket) return;

        this.socket = null;

        this.failAllPending(
            new DeviceError('Connection closed', 'offline'),
        );

        this.setStatus('closed');

        this.scheduleReconnect();
    }

    private scheduleReconnect(): void {
        if (!this.wanted || this.reconnectTimer) return;

        this.reconnectTimer = setTimeout(() => {
            this.reconnectTimer = null;
            this.open();
        }, this.reconnectDelayMs);
    }

    private clearReconnect(): void {
        if (this.reconnectTimer) {
            clearTimeout(this.reconnectTimer);
            this.reconnectTimer = null;
        }
    }

    private failAllPending(error: Error): void {
        for (const entry of this.pending.values()) {
            clearTimeout(entry.timer);
            entry.reject(error);
        }

        this.pending.clear();
    }

    private setStatus(status: ConnectionStatus): void {
        if (this.currentStatus === status) return;

        this.currentStatus = status;

        this.emit({
            kind: 'status',
            status,
        });
    }

    private emit(event: TransportEvent): void {
        for (const listener of this.listeners) {
            listener(event);
        }
    }
}
