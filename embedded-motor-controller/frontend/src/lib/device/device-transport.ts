import type {
    CommandName,
    CommandParams,
    CommandResult,
    ConnectionStatus,
} from './device.types';

/** A failed command, carrying whatever the firmware told us. */
export class DeviceError extends Error {
    constructor(
        message: string,
        readonly code: string,
        readonly rejectedFields = 0,
    ) {
        super(message);
        this.name = 'DeviceError';
    }
}

export type TransportEvent =
    | { kind: 'status'; status: ConnectionStatus }
    | { kind: 'traffic'; direction: 'out' | 'in'; text: string };

export type TransportListener = (event: TransportEvent) => void;

/**
 * The port. Everything above this line is transport-agnostic;
 * a mock or serial adapter can be dropped in without touching the service.
 */
export interface DeviceTransport {
    readonly status: ConnectionStatus;

    connect(): void;
    disconnect(): void;

    /**
     * Commands with no parameters are called as send('get_config');
     * the rest require their payload.
     */
    send<K extends CommandName>(
        command: K,
        ...args: CommandParams<K> extends void ? [] : [params: CommandParams<K>]
    ): Promise<CommandResult<K>>;

    subscribe(listener: TransportListener): () => void;
}