import type { Component } from 'svelte';

import JogPanel from '../jog/JogPanel.svelte';
import PinsPanel from '../pins/PinsPanel.svelte';
import TuningPanel from '../tuning/TuningPanel.svelte';
import AboutPanel from '../about/AboutPanel.svelte';

export type PanelId = 'jog' | 'pins' | 'tuning' | 'about';

export interface PanelDefinition {
    id: PanelId;
    label: string;
    purpose: string;
    component: Component;
}

/** Single source of truth for both the nav and the grid. */
export const PANELS: PanelDefinition[] = [
{
    id: 'jog',
    label: 'Jog',
    purpose: 'Move the motors',
    component: JogPanel,
},
{
    id: 'pins',
    label: 'Pins',
    purpose: 'Wiring and mechanics',
    component: PinsPanel,
},
{
    id: 'tuning',
    label: 'Tuning',
    purpose: 'Limits and driver settings',
    component: TuningPanel,
},
{
    id: 'about',
    label: 'About',
    purpose: 'Firmware and diagnostics',
    component: AboutPanel,
},
];

export const DEFAULT_PANEL: PanelId = 'jog';