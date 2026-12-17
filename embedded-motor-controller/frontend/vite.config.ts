import path from 'node:path'
import { defineConfig } from 'vite';
import { svelte } from '@sveltejs/vite-plugin-svelte';
import { viteSingleFile } from 'vite-plugin-singlefile';
import { inlineSvg } from './vite-plugin-inline-svg';

export default defineConfig({
  plugins: [svelte(), inlineSvg(), viteSingleFile()],
  base: './',
  define: {
    __BUILD_TIME__: JSON.stringify(new Date().toISOString()),
  },
  build: {
    outDir: 'dist',
    emptyOutDir: true,
    target: 'es2020',
    cssCodeSplit: false,
    assetsInlineLimit: 100_000_000,
    reportCompressedSize: true,
  },
  server: {
    port: 5173,
    proxy: {
      '/ws': { target: 'ws://192.168.4.1:80', ws: true, changeOrigin: true },
    },
  },
  resolve: {
    alias: {
      $lib: path.resolve('./src/lib'),
    },
  },
});