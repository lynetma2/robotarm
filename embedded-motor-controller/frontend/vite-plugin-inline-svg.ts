import type { Plugin } from 'vite';

/**
 * Folds every emitted .svg into index.html so the build yields exactly one file.
 *  - <link rel="icon" href="…svg">      → data: URI
 *  - <img src="…svg">                   → data: URI
 *  - <use href="icons.svg#id">          → inline sprite + <use href="#id">
 */
export function inlineSvg(): Plugin {
    return {
        name: 'motorbench-inline-svg',
        enforce: 'post',
        apply: 'build',
        transformIndexHtml: {
            order: 'post',
            handler(html, ctx) {
                const bundle = ctx.bundle;
                if (!bundle) return html;

                const svgAssets = Object.keys(bundle).filter((f) => f.endsWith('.svg'));
                if (svgAssets.length === 0) return html;

                const sourceOf = (file: string): string | null => {
                    const a = bundle[file] as { type?: string; source?: unknown } | undefined;
                    if (!a || a.type !== 'asset') return null;
                    return typeof a.source === 'string'
                        ? a.source
                        : Buffer.from(a.source as Uint8Array).toString('utf8');
                };

                const baseOf = (f: string) => f.split('/').pop() as string;
                const dataUri = (svg: string) =>
                    'data:image/svg+xml,' + encodeURIComponent(svg.replace(/\s+/g, ' ').trim());

                let out = html;
                const sprites: string[] = [];

                for (const file of svgAssets) {
                    const svg = sourceOf(file);
                    if (svg === null) continue;
                    const base = baseOf(file);
                    const esc = base.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');

                    // Sprite references: keep symbols in the document, drop the fetch.
                    const useRe = new RegExp(`(href|xlink:href)=(["'])[./]*${esc}#([^"']+)\\2`, 'g');
                    const used = [...out.matchAll(useRe)].map((m) => m[3]);
                    if (used.length > 0) {
                        const inner = svg
                            .replace(/<\?xml[\s\S]*?\?>/g, '')
                            .replace(/<!DOCTYPE[\s\S]*?>/gi, '')
                            .replace(/^[\s\S]*?<svg[^>]*>/i, '')
                            .replace(/<\/svg>\s*$/i, '');
                        sprites.push(
                            `<svg xmlns="http://www.w3.org/2000/svg" width="0" height="0" ` +
                            `style="position:absolute;width:0;height:0;overflow:hidden" ` +
                            `aria-hidden="true" focusable="false">${inner}</svg>`
                        );
                        out = out.replace(useRe, (_m, attr: string, _q: string, id: string) => `${attr}="#${id}"`);
                        delete bundle[file];
                        continue;
                    }

                    // Everything else becomes a data URI.
                    const uri = dataUri(svg);
                    const refRe = new RegExp(`(href|src)=(["'])[./]*${esc}\\2`, 'g');
                    if (refRe.test(out)) {
                        out = out.replace(refRe, (_m, attr: string) => `${attr}="${uri}"`);
                        delete bundle[file];
                    }
                }

                if (sprites.length > 0) {
                    out = out.includes('<body')
                        ? out.replace(/<body([^>]*)>/i, `<body$1>${sprites.join('')}`)
                        : sprites.join('') + out;
                }

                return out;
            },
        },
    };
}