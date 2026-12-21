
export type JogDirection = -1 | 1;

export type JogMode = 'idle' | 'momentary' | 'latched';

export type ScopeKey = 'm1' | 'm2' | 'both';

export type DegreeMode = 'moveTo' | 'moveAmount';

export const SCOPE_BY_PROFILE: readonly ScopeKey[] = [
    'm1',
    'm2',
    'both',
];

export const PROFILE_BY_SCOPE: Record<ScopeKey, number> = {
    m1: 0,
    m2: 1,
    both: 2,
};
