<script lang="ts">
  let theme = $state<'light' | 'dark'>('light');
  let probes = $state(0);

  const buildTime = __BUILD_TIME__;
  const isDev = import.meta.env.DEV;
  const origin = $derived(location.protocol === 'file:' ? 'local file' : location.host);

  function toggleTheme() {
    theme = theme === 'light' ? 'dark' : 'light';
    document.documentElement.setAttribute('data-theme', theme);
  }
</script>

<main style="max-width:640px;margin:0 auto;padding:24px 16px">
  <header style="display:flex;align-items:center;gap:10px;margin-bottom:16px">
    <svg width="28" height="28" viewBox="0 0 48 48" fill="none" aria-hidden="true">
      <rect x="6" y="6" width="36" height="36" rx="9" fill="var(--surface-3)" stroke="var(--border-2)"/>
      <circle cx="24" cy="24" r="11" fill="var(--surface-2)" stroke="var(--cyan-br)" stroke-width="1.6"/>
      <circle cx="24" cy="24" r="3.6" fill="var(--amber-br)"/>
    </svg>
    <strong style="letter-spacing:.4px">MOTOR<span style="color:var(--amber)">BENCH</span></strong>
    <span style="flex:1"></span>
    <span class="tag {isDev ? 'dev' : 'ok'}">{isDev ? 'DEV SERVER' : 'EMBEDDED'}</span>
  </header>

  <section class="card">
    <h1 style="margin:0 0 4px;font-size:16px">Frontend pipeline verified</h1>
    <p style="margin:0 0 14px;font-size:12.5px;color:var(--muted)">
      Svelte 5 → Vite → single-file HTML → embedded in firmware. UI port comes next.
    </p>

    <dl style="display:grid;grid-template-columns:auto 1fr;gap:6px 14px;margin:0;font-size:12.5px">
      <dt style="color:var(--muted);font-weight:600">Built</dt>
      <dd style="margin:0;font-family:var(--fm)">{buildTime}</dd>
      <dt style="color:var(--muted);font-weight:600">Served from</dt>
      <dd style="margin:0;font-family:var(--fm)">{origin}</dd>
      <dt style="color:var(--muted);font-weight:600">Reactivity</dt>
      <dd style="margin:0;font-family:var(--fm)">{probes} toggle{probes === 1 ? '' : 's'}</dd>
    </dl>

    <div style="height:1px;background:var(--border);margin:14px 0"></div>
    <button class="btn" onclick={() => { toggleTheme(); probes++; }}>
      Toggle theme — currently {theme}
    </button>
  </section>
</main>