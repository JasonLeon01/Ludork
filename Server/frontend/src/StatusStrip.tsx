import type { ProjectStatus } from './api.ts';
import { ArrowRightIcon, ChevronDownIcon, ChevronRightIcon } from './Icons.tsx';
import { formatBytes, formatUptime } from './luaFormat.ts';

interface StatusStripProps {
  status: ProjectStatus | null;
  loading: boolean;
  lastUpdated: Date | null;
  collapsed: boolean;
  onToggleCollapse: () => void;
  onOpenQuery: () => void;
}

export function StatusStrip({ status, loading, lastUpdated, collapsed, onToggleCollapse, onOpenQuery }: StatusStripProps) {
  const luaState = status?.lua.state ?? 'starting';
  const stateLabel = luaState === 'ready' ? 'Ready' : luaState === 'starting' ? 'Starting' : 'Unavailable';
  const updatedText = lastUpdated ? lastUpdated.toLocaleTimeString(undefined, { hour: '2-digit', minute: '2-digit', second: '2-digit' }) : '';

  if (collapsed) {
    return <section className="status-compact" aria-label="Server status summary">
      <div className="status-compact-items">
        <span className={`status-pill status-${luaState}`}><span className="status-dot" />Lua {stateLabel}</span>
        {status && <>
          <span className="status-compact-metric"><strong>{status.network.onlineSessions}</strong> online</span>
          <span className="status-compact-sep" aria-hidden>·</span>
          <span className="status-compact-metric"><strong>{status.storage.accountCount}</strong> accounts</span>
          <span className="status-compact-sep" aria-hidden>·</span>
          <span className="status-compact-metric">Up {formatUptime(status.uptimeSeconds)}</span>
        </>}
        {updatedText && <span className="status-updated">Synced {updatedText}</span>}
      </div>
      <button type="button" className="btn-ghost btn-xs" onClick={onToggleCollapse} aria-expanded={false}>
        <ChevronRightIcon size={14} /><span>Show overview</span>
      </button>
    </section>;
  }

  return <section className="status-strip" aria-label="Server status overview">
    <div className="status-strip-head">
      <div className="status-strip-title">
        <span className="eyebrow">RUNTIME OVERVIEW</span>
        {updatedText && <span className="status-updated">Synced {updatedText}</span>}
      </div>
      <button type="button" className="btn-ghost btn-xs" onClick={onToggleCollapse} aria-expanded={true}>
        <ChevronDownIcon size={14} /><span>Hide overview</span>
      </button>
    </div>
    <div className="bento-grid">
      <article className="bento-card">
        <div className="bento-top">
          <span className="bento-label">Lua Runtime</span>
          <span className={`status-pill status-${luaState}`}><span className="status-dot" />{loading && !status ? 'Checking' : stateLabel}</span>
        </div>
        <div className="bento-value mono" title={status?.lua.entry ?? ''}>{status ? status.lua.entry : '—'}</div>
        <div className="bento-meta">
          {status ? <>Up {formatUptime(status.uptimeSeconds)} · {status.lua.restarts} {status.lua.restarts === 1 ? 'restart' : 'restarts'}</> : 'Loading runtime telemetry…'}
        </div>
        <div className="bento-meta">
          {status && <>{formatBytes(status.lua.memoryBytes)} Lua · {status.lua.children} child VMs · {status.lua.tickDelayMs} ms tick lag</>}
        </div>
      </article>

      <article className="bento-card">
        <div className="bento-top">
          <span className="bento-label">Sessions & Queue</span>
          <span className="bento-chip">{status ? <>{status.lua.activeInvocations} active</> : '—'}</span>
        </div>
        <div className="bento-value tabular">{status ? status.network.onlineSessions : '—'}<span className="bento-unit">online</span></div>
        <div className="bento-meta">
          {status ? <>{status.lua.queuedInvocations} queued · {status.lua.hostCalls} awaiting host · {status.network.boundSessions} bound</> : 'Checking connections…'}
        </div>
        <div className="bento-meta">
          {status && <>{status.lua.activeInvocations + status.lua.queuedInvocations} / {status.lua.maxRequests} calls · {formatBytes(status.lua.queuedBytes)} / {formatBytes(status.lua.maxRequestBytes)}</>}
        </div>
        <div className="bento-meta">{status && <>{status.lua.rejected} rejected · {status.lua.timeouts} timeouts · {status.network.sendFailures} failed sends</>}</div>
      </article>

      <article className="bento-card">
        <div className="bento-top">
          <span className="bento-label">Project</span>
          <button type="button" className="bento-link" onClick={onOpenQuery}>
            <span>Query</span><ArrowRightIcon size={13} />
          </button>
        </div>
        <div className="bento-value tabular">{status ? status.storage.accountCount : '—'}<span className="bento-unit">{status?.storage.accountCount === 1 ? 'account' : 'accounts'}</span></div>
        <div className="bento-meta">
          {status ? <>{status.storage.categoryNames.length}{status.storage.categoryScanTruncated ? '+' : ''} {status.storage.categoryNames.length === 1 ? 'category' : 'categories'} discovered</> : 'Scanning project storage…'}
        </div>
        <div className="bento-meta">{status && <>{status.lua.channels} channels · {status.storage.fieldCount} fields</>}</div>
        {status && <>
          <div className="bento-meta">Game port {status.policy.gamePort} · Admin port {status.policy.managementPort}</div>
          <div className="bento-meta">{status.localMode ? 'Local · 127.0.0.1' : <>{status.policy.trustedProxyCount} trusted {status.policy.trustedProxyCount === 1 ? 'proxy' : 'proxies'}</>}</div>
        </>}
      </article>

      <article className="bento-card">
        <div className="bento-top">
          <span className="bento-label">Storage</span>
          <span className="bento-chip">{!status ? '—' : !status.storage.writable ? 'Read only' : status.storage.compacting ? 'Compacting' : 'Ready'}</span>
        </div>
        <div className="bento-value tabular">{status ? formatBytes(status.storage.walBytes) : '—'}<span className="bento-unit">WAL</span></div>
        <div className="bento-meta">{status && <>{status.storage.queueDepth} pending · {formatBytes(status.storage.queueBytes)} queued</>}</div>
        <div className="bento-meta">{status && <>{status.storage.commits} commits · {status.storage.syncs} flushes · {status.storage.compactions} compactions</>}</div>
        <div className="bento-meta">{status && <>{formatBytes(status.storage.cacheBytes)} cache · {status.storage.cacheHits} hits · {status.storage.cacheMisses} misses</>}</div>
      </article>
    </div>
  </section>;
}
