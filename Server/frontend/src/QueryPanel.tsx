import { useEffect, useRef, useState } from 'react';
import type { FormEvent } from 'react';
import { ApiFailure, queryString, requestJson } from './api.ts';
import type { SearchMatch, SearchResponse } from './api.ts';
import { AlertIcon, ArrowRightIcon, CheckIcon, ClearIcon, CopyIcon, FileIcon, SearchIcon } from './Icons.tsx';
import { formatPath, formatScalar } from './luaFormat.ts';

interface QueryPanelProps {
  project: string;
  categoryNames: string[];
  onExpired: () => void;
  onInspect: (account: string, category: string, path: string[], field: string) => void;
}

function CopyMatchButton({ text }: { text: string }) {
  const [copied, setCopied] = useState(false);
  const timer = useRef<ReturnType<typeof setTimeout> | undefined>(undefined);
  useEffect(() => () => { if (timer.current !== undefined) clearTimeout(timer.current); }, []);
  async function copy() {
    try {
      await window.navigator.clipboard?.writeText(text);
      setCopied(true);
      if (timer.current !== undefined) clearTimeout(timer.current);
      timer.current = setTimeout(() => setCopied(false), 1400);
    } catch { /* Clipboard may be unavailable. */ }
  }
  return <button type="button" className="btn-ghost btn-xs" onClick={() => void copy()} aria-label="Copy value">
    {copied ? <CheckIcon size={13} /> : <CopyIcon size={13} />}<span>{copied ? 'Copied' : 'Copy'}</span>
  </button>;
}

export function QueryPanel({ project, categoryNames, onExpired, onInspect }: QueryPanelProps) {
  const [query, setQuery] = useState('');
  const [account, setAccount] = useState('');
  const [category, setCategory] = useState('');
  const [field, setField] = useState('');
  const [valueType, setValueType] = useState('');
  const [limit, setLimit] = useState('50');
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState('');
  const [result, setResult] = useState<SearchResponse | null>(null);
  const abortRef = useRef<AbortController | null>(null);
  const inputRef = useRef<HTMLInputElement | null>(null);

  useEffect(() => () => abortRef.current?.abort(), []);

  useEffect(() => {
    const onKeyDown = (event: KeyboardEvent) => {
      if ((event.metaKey || event.ctrlKey) && event.key.toLowerCase() === 'k') {
        event.preventDefault();
        inputRef.current?.focus();
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, []);

  async function runSearch(overrides?: { q?: string; account?: string; category?: string; field?: string; type?: string; limit?: string }) {
    abortRef.current?.abort();
    const controller = new AbortController();
    abortRef.current = controller;
    setLoading(true);
    setError('');
    const qs = queryString({
      q: (overrides?.q ?? query).trim(),
      account: (overrides?.account ?? account).trim(),
      category: (overrides?.category ?? category).trim(),
      field: (overrides?.field ?? field).trim(),
      type: overrides?.type ?? valueType,
      limit: overrides?.limit ?? limit
    });
    try {
      const data = await requestJson<SearchResponse>(project, `/search${qs}`, { signal: controller.signal });
      if (!controller.signal.aborted) setResult(data);
    } catch (reason) {
      if (controller.signal.aborted) return;
      if (reason instanceof ApiFailure && reason.status === 401) { onExpired(); return; }
      setError(reason instanceof Error ? reason.message : 'The query failed.');
    } finally {
      if (!controller.signal.aborted) setLoading(false);
    }
  }

  function handleSubmit(event: FormEvent) {
    event.preventDefault();
    void runSearch();
  }

  function resetAll() {
    setQuery('');
    setAccount('');
    setCategory('');
    setField('');
    setValueType('');
    setLimit('50');
    setError('');
    setResult(null);
  }

  function quickCategory(name: string) {
    setCategory(name);
    void runSearch({ category: name });
  }

  function matchDisplayValue(match: SearchMatch): string {
    if (match.valueType === 'table') {
      const count = match.entryCount ?? 0;
      return `{ ${count} ${count === 1 ? 'entry' : 'entries'} }`;
    }
    return formatScalar(match.value);
  }

  return <main className="query-panel">
    <form className="query-card" onSubmit={handleSubmit}>
      <div className="query-bar">
        <div className="input-well query-main-input">
          <SearchIcon size={16} className="input-lead" />
          <input
            ref={inputRef}
            type="text"
            placeholder="Search keys or values across accounts… (Ctrl/⌘K)"
            value={query}
            onChange={event => setQuery(event.target.value)}
            maxLength={128}
          />
          {query && <button type="button" className="input-action" onClick={() => setQuery('')} aria-label="Clear search"><ClearIcon size={15} /></button>}
        </div>
        <button type="submit" className="btn-primary" disabled={loading}>
          {loading ? 'Querying…' : 'Run Query'}
        </button>
        <button type="button" className="btn-secondary" onClick={resetAll} disabled={loading}>Reset</button>
      </div>

      <div className="query-filters">
        <label className="query-filter">
          <span>Account</span>
          <input type="text" placeholder="Contains…" value={account} onChange={event => setAccount(event.target.value)} maxLength={64} />
        </label>
        <label className="query-filter">
          <span>Category</span>
          <input
            type="text"
            list="discovered-categories"
            placeholder="Any category…"
            value={category}
            onChange={event => setCategory(event.target.value)}
            maxLength={64}
          />
          <datalist id="discovered-categories">
            {categoryNames.map(name => <option key={name} value={name} />)}
          </datalist>
        </label>
        <label className="query-filter">
          <span>Field / Path</span>
          <input type="text" placeholder="Key name…" value={field} onChange={event => setField(event.target.value)} maxLength={128} />
        </label>
        <label className="query-filter query-filter-compact">
          <span>Type</span>
          <select value={valueType} onChange={event => setValueType(event.target.value)}>
            <option value="">All types</option>
            <option value="string">String</option>
            <option value="int">Integer</option>
            <option value="float">Float</option>
            <option value="bool">Boolean</option>
            <option value="table">Table</option>
          </select>
        </label>
        <label className="query-filter query-filter-compact">
          <span>Limit</span>
          <select value={limit} onChange={event => setLimit(event.target.value)}>
            <option value="50">50</option>
            <option value="100">100</option>
            <option value="200">200</option>
          </select>
        </label>
      </div>

      {categoryNames.length > 0 && <div className="quick-chips" aria-label="Quick category filters">
        <span className="quick-chips-label">Categories:</span>
        {categoryNames.slice(0, 12).map(name => (
          <button
            key={name}
            type="button"
            className={`chip-btn ${category === name ? 'active' : ''}`}
            onClick={() => quickCategory(name)}
          >
            <FileIcon size={12} /><span>{name}</span>
          </button>
        ))}
      </div>}
    </form>

    {error && <div role="alert" className="alert-banner"><AlertIcon size={16} /><span>{error}</span></div>}

    <section className="query-results-shell" aria-label="Query results">
      {result ? <>
        <div className="query-results-bar">
          <div className="query-stats">
            <strong>{result.matches.length}</strong> {result.matches.length === 1 ? 'match' : 'matches'}
            <span className="status-compact-sep" aria-hidden>·</span>
            <span>{result.scannedAccounts} {result.scannedAccounts === 1 ? 'account' : 'accounts'}</span>
            <span className="status-compact-sep" aria-hidden>·</span>
            <span>{result.scannedFiles} {result.scannedFiles === 1 ? 'category' : 'categories'} scanned</span>
          </div>
          <div className="query-badges">
            {result.truncated && <span className="warn-pill">Scan limit reached · Narrow filters for full coverage</span>}
            {result.skippedFiles > 0 && <span className="warn-pill">{result.skippedFiles} unreadable {result.skippedFiles === 1 ? 'category' : 'categories'} skipped</span>}
          </div>
        </div>
        {result.matches.length > 0 ? <div className="query-list">
          {result.matches.map((match, index) => {
            const displayValue = matchDisplayValue(match);
            const pathString = formatPath(match.path);
            return <article key={`${match.account}/${match.category}/${pathString}/${index}`} className="query-row">
              <div className="query-row-main">
                <div className="query-row-loc">
                  <span className="loc-account">{match.account}</span>
                  <span className="loc-sep" aria-hidden>/</span>
                  <span className="loc-category">{match.category}</span>
                  <code className="loc-path">{pathString}</code>
                </div>
                <div className="query-row-value">
                  <code className={`lua-scalar lua-val-${match.valueType}`}>{displayValue}</code>
                  <span className={`lua-type lua-type-${match.valueType}`}>{match.valueType}</span>
                </div>
              </div>
              <div className="query-row-actions">
                <CopyMatchButton text={displayValue} />
                <button type="button" className="btn-secondary btn-xs" onClick={() => onInspect(match.account, match.category, match.path, match.field)}>
                  <span>Inspect</span><ArrowRightIcon size={13} />
                </button>
              </div>
            </article>;
          })}
        </div> : <div className="empty-state" role="status">
          <div className="empty-icon"><SearchIcon size={24} /></div>
          <h3>No matching entries</h3>
          <p>Try broadening your keyword, account, category, or type filters.</p>
        </div>}
      </> : loading ? <div className="skeleton-list" role="status" aria-label="Running query">
        <div className="skeleton-row" /><div className="skeleton-row" /><div className="skeleton-row" />
      </div> : <div className="empty-state" role="status">
        <div className="empty-icon"><SearchIcon size={24} /></div>
        <h3>Query project storage</h3>
        <p>Search keys and values across accounts and categories, or click a category above to preview top-level fields.</p>
      </div>}
    </section>
  </main>;
}
