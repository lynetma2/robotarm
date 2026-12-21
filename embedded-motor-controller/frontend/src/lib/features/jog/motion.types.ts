
export type JogDirection = -1 | 1;

export type JogMode = 'momentary' | 'continuous';

export type ScopeKey = 'm1' | 'm2' | 'both';

export type DegreeMode = 'moveTo' | 'moveAmount';

export type MotionState =
    | {
    type: 'idle';
}
    | {
    type: 'jog';
    direction: JogDirection;
    mode: JogMode;
}
    | {
    type: 'degree';
    mode: DegreeMode;
    target: number;
};

export interface DegreeSettings {
    mode: DegreeMode;
    moveTo: number;
    moveAmount: number;
}

export type SpeedSettings = Record<ScopeKey, number>;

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
