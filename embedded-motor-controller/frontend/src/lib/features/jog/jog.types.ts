export type JogDirection = -1 | 1;

export type JogMode = 'idle' | 'momentary' | 'latched';

export type ScopeKey = 'm1' | 'm2' | 'both';

export type DegreeScopeKey = 'moveTo' | 'moveAmount';

/** Firmware motion.profile is the source of truth for the active target. */
export const SCOPE_BY_PROFILE: readonly ScopeKey[] = ['m1', 'm2', 'both'];

export const PROFILE_BY_SCOPE: Record<ScopeKey, number> = {
    m1: 0,
    m2: 1,
    both: 2,
};