import { useCallback, useEffect, useRef, useState } from 'react';
import { ApiFailure, request, requestJson } from './api.ts';
import type { ProjectStatus } from './api.ts';
import { DataBrowser } from './DataBrowser.tsx';
import {
  AlertIcon, BrandMark, CheckIcon, CopyIcon, LogOutIcon, MonitorIcon, MoonIcon, SearchIcon, SunIcon, TreeIcon
} from './Icons.tsx';
import { Login } from './Login.tsx';
import { QueryPanel } from './QueryPanel.tsx';
import { StatusStrip } from './StatusStrip.tsx';
import { useThemePreference } from './theme.ts';

type WorkspaceTab = 'inspector' | 'query';

interface HashState {
  tab: WorkspaceTab;
  account: string;
  category: string;
}

const OVERVIEW_STORAGE_KEY = 'ludork-server-overview-collapsed';

function readHashState(): HashState {
  const params = new URLSearchParams(window.location.hash.replace(/^#/, ''));
  return {
    tab: params.get('tab') === 'query' ? 'query' : 'inspector',
    account: params.get('account') ?? '',
    category: params.get('category') ?? ''
  };
}

function writeHashState(state: HashState): void {
  const params = new URLSearchParams();
  if (state.tab === 'query') params.set('tab', 'query');
  if (state.account) params.set('account', state.account);
  if (state.category) params.set('category', state.category);
  const next = params.toString();
  const desired = next ? `#${next}` : '';
  if (window.location.hash !== desired) {
    window.history.replaceState(null, '', `${window.location.pathname}${window.location.search}${desired}`);
  }
}

function readOverviewCollapsed(): boolean {
  try { return window.localStorage.getItem(OVERVIEW_STORAGE_KEY) === '1'; }
  catch { return false; }
}

export function App() {
  let project = '';
  try { project = decodeURIComponent(window.location.pathname.split('/').filter(Boolean)[0] ?? ''); }
  catch { /* Invalid URL escapes are displayed as an unselected project. */ }

  const local = document.documentElement.hasAttribute('data-local');
  const { preference, cycle: cycleTheme } = useThemePreference();

  const [signedIn, setSignedIn] = useState(false);
  const [checking, setChecking] = useState(true);
  const [error, setError] = useState('');

  const initialHash = useRef<HashState | null>(null);
  if (initialHash.current === null) initialHash.current = readHashState();

  const [activeTab, setActiveTab] = useState<WorkspaceTab>(initialHash.current.tab);
  const [selectedAccount, setSelectedAccount] = useState(initialHash.current.account);
  const [selectedCategory, setSelectedCategory] = useState(initialHash.current.category);
  const [highlight, setHighlight] = useState<{ path: string[]; field: string } | null>(null);

  const [status, setStatus] = useState<ProjectStatus | null>(null);
  const [statusLoading, setStatusLoading] = useState(false);
  const [lastUpdated, setLastUpdated] = useState<Date | null>(null);
  const [revision, setRevision] = useState(0);
  const [autoRefreshSeconds, setAutoRefreshSeconds] = useState(0);
  const [overviewCollapsed, setOverviewCollapsed] = useState<boolean>(() => readOverviewCollapsed());
  const [copiedUrl, setCopiedUrl] = useState(false);

  const expired = useCallback(() => {
    setSignedIn(false);
    setStatus(null);
    setError('Your session has ended. Sign in again.');
  }, []);

  useEffect(() => {
    if (!project) { setChecking(false); return; }
    const controller = new AbortController();
    void request(project, '/session', { signal: controller.signal }).then(() => setSignedIn(true)).catch((reason: unknown) => {
      if (!controller.signal.aborted && !(reason instanceof ApiFailure && reason.status === 401)) {
        setError(reason instanceof Error ? reason.message : 'Could not connect to the server.');
      }
    }).finally(() => { if (!controller.signal.aborted) setChecking(false); });
    return () => controller.abort();
  }, [project]);

  useEffect(() => {
    if (!signedIn || !project) return;
    const controller = new AbortController();
    setStatusLoading(true);
    void requestJson<ProjectStatus>(project, '/status', { signal: controller.signal }).then(data => {
      if (controller.signal.aborted) return;
      setStatus(data);
      setLastUpdated(new Date());
    }).catch((reason: unknown) => {
      if (controller.signal.aborted) return;
      if (reason instanceof ApiFailure && reason.status === 401) { expired(); return; }
      setError(reason instanceof Error ? reason.message : 'Could not load server status.');
    }).finally(() => { if (!controller.signal.aborted) setStatusLoading(false); });
    return () => controller.abort();
  }, [signedIn, project, revision, expired]);

  useEffect(() => {
    if (!signedIn || autoRefreshSeconds <= 0) return;
    const timer = setInterval(() => {
      if (document.visibilityState === 'visible') setRevision(value => value + 1);
    }, autoRefreshSeconds * 1000);
    return () => clearInterval(timer);
  }, [signedIn, autoRefreshSeconds]);

  useEffect(() => {
    if (!signedIn) return;
    writeHashState({ tab: activeTab, account: selectedAccount, category: selectedCategory });
  }, [signedIn, activeTab, selectedAccount, selectedCategory]);

  useEffect(() => {
    const syncFromHash = () => {
      const next = readHashState();
      setActiveTab(next.tab);
      setSelectedAccount(next.account);
      setSelectedCategory(next.category);
    };
    window.addEventListener('hashchange', syncFromHash);
    return () => window.removeEventListener('hashchange', syncFromHash);
  }, []);

  const triggerRefresh = useCallback(() => setRevision(value => value + 1), []);

  useEffect(() => {
    if (!signedIn) return;
    const onKeyDown = (event: KeyboardEvent) => {
      const target = event.target as HTMLElement | null;
      const isEditable = target && (target.tagName === 'INPUT' || target.tagName === 'TEXTAREA' || target.tagName === 'SELECT' || target.isContentEditable);
      if (!isEditable && !event.metaKey && !event.ctrlKey && !event.altKey && event.key.toLowerCase() === 'r') {
        event.preventDefault();
        triggerRefresh();
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [signedIn, triggerRefresh]);

  function toggleOverview() {
    setOverviewCollapsed(current => {
      const next = !current;
      try { window.localStorage.setItem(OVERVIEW_STORAGE_KEY, next ? '1' : '0'); }
      catch { /* Ignore storage restrictions. */ }
      return next;
    });
  }

  const handleInspectMatch = useCallback((account: string, category: string, path: string[], field: string) => {
    setSelectedAccount(account);
    setSelectedCategory(category);
    setHighlight({path, field});
    setActiveTab('inspector');
  }, []);

  const clearHighlight = useCallback(() => setHighlight(null), []);

  async function logout() {
    try {
      await request(project, '/logout', { method: 'POST' });
      setSignedIn(false);
      setStatus(null);
      setHighlight(null);
      setError('');
      if (window.location.hash) {
        window.history.replaceState(null, '', `${window.location.pathname}${window.location.search}`);
      }
    } catch (reason) {
      setError(reason instanceof Error ? reason.message : 'Could not sign out.');
    }
  }

  async function copyExampleUrl() {
    try {
      await window.navigator.clipboard?.writeText('http://host:3333/project/');
      setCopiedUrl(true);
      setTimeout(() => setCopiedUrl(false), 1500);
    } catch { /* Ignore clipboard errors. */ }
  }

  const themeTitle = preference === 'system' ? 'Theme: System (click for Light)' : preference === 'light' ? 'Theme: Light (click for Dark)' : 'Theme: Dark (click for System)';
  const themeIcon = preference === 'system' ? <MonitorIcon size={16} /> : preference === 'light' ? <SunIcon size={16} /> : <MoonIcon size={16} />;

  return <div className="app-root">
    <header className="topbar">
      <div className="topbar-inner">
        <div className="topbar-left">
          <div className="brand">
            <BrandMark size={28} />
            <span className="brand-name">Ludork Server</span>
          </div>
          {project && <>
            <span className="brand-slash" aria-hidden>/</span>
            <span className="project-pill" title={project}>
              {local && <span className="local-dot" title="Local loopback mode" />}
              <span className="project-pill-name">{project}</span>
            </span>
          </>}
        </div>

        {signedIn && (
          <nav className="segmented topbar-nav" aria-label="Workspace view">
            <button
              type="button"
              className={activeTab === 'inspector' ? 'active' : ''}
              aria-current={activeTab === 'inspector' ? 'page' : undefined}
              onClick={() => setActiveTab('inspector')}
            >
              <TreeIcon size={14} /><span>Data Inspector</span>
            </button>
            <button
              type="button"
              className={activeTab === 'query' ? 'active' : ''}
              aria-current={activeTab === 'query' ? 'page' : undefined}
              onClick={() => setActiveTab('query')}
            >
              <SearchIcon size={14} /><span>Global Query</span>
            </button>
          </nav>
        )}

        <div className="topbar-right">
          {signedIn && <>
            <span className="readonly-pill" title="Management website is strictly read-only">
              <span className="readonly-dot" />Read-only
            </span>
            <label className="autorefresh-wrap" title="Automatic refresh interval">
              <span className="sr-only">Auto refresh interval</span>
              <select
                className="autorefresh-select"
                value={autoRefreshSeconds}
                onChange={event => setAutoRefreshSeconds(Number(event.target.value))}
                aria-label="Auto refresh interval"
              >
                <option value={0}>Auto: Off</option>
                <option value={5}>Auto: 5s</option>
                <option value={15}>Auto: 15s</option>
                <option value={30}>Auto: 30s</option>
              </select>
            </label>
          </>}

          <button type="button" className="btn-icon-circle" onClick={cycleTheme} title={themeTitle} aria-label={themeTitle}>
            {themeIcon}
          </button>

          {signedIn && (
            <button type="button" className="btn-quiet-pill" onClick={() => void logout()}>
              <LogOutIcon size={14} /><span>Sign out</span>
            </button>
          )}
        </div>
      </div>
    </header>

    <div className="shell">
      {!project ? (
        <main className="welcome-wrap">
          <section className="welcome-card">
            <BrandMark size={52} />
            <p className="eyebrow">LUDORK SERVER MANAGEMENT</p>
            <h1>Open a project</h1>
            <p>Navigate to the path matching the project name configured during deployment.</p>
            <div className="url-chip">
              <code>http://host:3333/project/</code>
              <button type="button" className="btn-ghost btn-xs" onClick={() => void copyExampleUrl()}>
                {copiedUrl ? <CheckIcon size={13} /> : <CopyIcon size={13} />}<span>{copiedUrl ? 'Copied' : 'Copy'}</span>
              </button>
            </div>
          </section>
        </main>
      ) : checking ? (
        <main className="welcome-wrap" role="status">
          <div className="connecting-box">
            <span className="spinner-ring" aria-hidden />
            <p>Connecting to <strong>{project}</strong>…</p>
          </div>
        </main>
      ) : signedIn ? (
        <div className="workspace">
          {error && <div role="alert" className="alert-banner"><AlertIcon size={16} /><span>{error}</span></div>}
          <StatusStrip
            status={status}
            loading={statusLoading}
            lastUpdated={lastUpdated}
            collapsed={overviewCollapsed}
            onToggleCollapse={toggleOverview}
            onOpenQuery={() => setActiveTab('query')}
          />
          {activeTab === 'inspector' ? (
            <DataBrowser
              project={project}
              categoryNames={status?.storage.categoryNames ?? []}
              selectedAccount={selectedAccount}
              selectedCategory={selectedCategory}
              highlightPath={highlight?.path ?? null}
              highlightField={highlight?.field}
              revision={revision}
              onSelectAccount={setSelectedAccount}
              onSelectCategory={setSelectedCategory}
              onClearHighlight={clearHighlight}
              onRefresh={triggerRefresh}
              onExpired={expired}
            />
          ) : (
            <QueryPanel
              project={project}
              categoryNames={status?.storage.categoryNames ?? []}
              onExpired={expired}
              onInspect={handleInspectMatch}
            />
          )}
        </div>
      ) : (
        <Login project={project} initialError={error} onSignedIn={() => { setSignedIn(true); setError(''); }} />
      )}
      <footer className="footer">
        <span>Ludork Server · Read-only Lua Data Inspector</span>
        {signedIn && <span className="footer-hints">Shortcuts: <code>/</code> Search · <code>↑↓</code> Accounts · <code>R</code> Refresh</span>}
      </footer>
    </div>
  </div>;
}
