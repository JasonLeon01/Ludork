import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { ApiFailure, queryString, requestJson, segment } from './api.ts';
import type { CategoryDocumentResponse } from './api.ts';
import {
  AlertIcon, CheckIcon, ChevronRightIcon, ClearIcon, CodeIcon, CollapseAllIcon, CopyIcon,
  DownloadIcon, ExpandAllIcon, FileIcon, FolderIcon, RefreshIcon, SearchIcon, SortIcon, TreeIcon
} from './Icons.tsx';
import { avatarTone, countNodes, formatBytes, formatLuaDocument, formatPath, formatTimestamp } from './luaFormat.ts';
import type { ValueTypeFilter } from './luaFormat.ts';
import { LuaDataTree, RawLuaView } from './LuaDataTree.tsx';
import type { ExpandCommand } from './LuaDataTree.tsx';

interface DataBrowserProps {
  project: string;
  categoryNames: string[];
  selectedAccount: string;
  selectedCategory: string;
  highlightPath: readonly string[] | null;
  revision: number;
  onSelectAccount: (account: string) => void;
  onSelectCategory: (category: string) => void;
  onClearHighlight: () => void;
  onRefresh: () => void;
  onExpired: () => void;
}

const TYPE_FILTERS: { id: ValueTypeFilter; label: string }[] = [
  { id: 'all', label: 'All' },
  { id: 'string', label: 'String' },
  { id: 'number', label: 'Number' },
  { id: 'bool', label: 'Bool' },
  { id: 'table', label: 'Table' }
];

export function DataBrowser({
  project,
  categoryNames,
  selectedAccount,
  selectedCategory,
  highlightPath,
  revision,
  onSelectAccount,
  onSelectCategory,
  onClearHighlight,
  onRefresh,
  onExpired
}: DataBrowserProps) {
  const [accounts, setAccounts] = useState<string[]>([]);
  const [categories, setCategories] = useState<string[]>([]);
  const [accountFilter, setAccountFilter] = useState('');
  const [categoryFilter, setCategoryFilter] = useState('');
  const [sortDesc, setSortDesc] = useState(false);
  const [documentData, setDocumentData] = useState<CategoryDocumentResponse | null>(null);
  const [error, setError] = useState('');
  const [loadingAccounts, setLoadingAccounts] = useState(true);
  const [loadingCategories, setLoadingCategories] = useState(false);
  const [loadingContent, setLoadingContent] = useState(false);
  const [viewMode, setViewMode] = useState<'tree' | 'raw'>('tree');
  const [fieldFilter, setFieldFilter] = useState('');
  const [typeFilter, setTypeFilter] = useState<ValueTypeFilter>('all');
  const [expandCommand, setExpandCommand] = useState<ExpandCommand | null>(null);
  const [copiedLua, setCopiedLua] = useState(false);

  const searchInputRef = useRef<HTMLInputElement | null>(null);
  const copyTimerRef = useRef<ReturnType<typeof setTimeout> | undefined>(undefined);
  const selectionRef = useRef({ account: selectedAccount, category: selectedCategory, categoryFilter });
  selectionRef.current = { account: selectedAccount, category: selectedCategory, categoryFilter };

  useEffect(() => () => { if (copyTimerRef.current !== undefined) clearTimeout(copyTimerRef.current); }, []);

  const failed = useCallback((reason: unknown, signal: AbortSignal) => {
    if (signal.aborted) return;
    if (reason instanceof ApiFailure && reason.status === 401) { onExpired(); return; }
    setError(reason instanceof Error ? reason.message : 'The request failed. Refresh to try again.');
  }, [onExpired]);

  useEffect(() => {
    const controller = new AbortController();
    setLoadingAccounts(true);
    setError('');
    const qs = queryString({ category: categoryFilter || undefined });
    void requestJson<{ accounts: string[] }>(project, `/accounts${qs}`, { signal: controller.signal }).then(data => {
      if (controller.signal.aborted) return;
      const next = data.accounts;
      setAccounts(next);
      if (!next.includes(selectionRef.current.account)) {
        onSelectAccount(next[0] ?? '');
        onSelectCategory('');
      }
    }).catch(reason => failed(reason, controller.signal)).finally(() => {
      if (!controller.signal.aborted) setLoadingAccounts(false);
    });
    return () => controller.abort();
  }, [project, categoryFilter, revision, failed, onSelectAccount, onSelectCategory]);

  useEffect(() => {
    setCategories([]);
    setDocumentData(null);
    if (!selectedAccount) { setLoadingCategories(false); return; }
    const controller = new AbortController();
    setLoadingCategories(true);
    setError('');
    void requestJson<{ categories: string[] }>(project, `/accounts/${segment(selectedAccount)}/categories`, { signal: controller.signal }).then(data => {
      if (controller.signal.aborted) return;
      const next = data.categories;
      setCategories(next);
      const currentCategory = selectionRef.current.category;
      if (!next.includes(currentCategory)) {
        const preferred = selectionRef.current.categoryFilter;
        onSelectCategory(preferred && next.includes(preferred) ? preferred : (next[0] ?? ''));
      }
    }).catch(reason => failed(reason, controller.signal)).finally(() => {
      if (!controller.signal.aborted) setLoadingCategories(false);
    });
    return () => controller.abort();
  }, [project, selectedAccount, revision, failed, onSelectCategory]);

  useEffect(() => {
    setDocumentData(null);
    setExpandCommand(null);
    if (!selectedAccount || !selectedCategory) { setLoadingContent(false); return; }
    const controller = new AbortController();
    setLoadingContent(true);
    setError('');
    void requestJson<CategoryDocumentResponse>(
      project,
      `/accounts/${segment(selectedAccount)}/categories/${segment(selectedCategory)}`,
      { signal: controller.signal }
    ).then(data => {
      if (!controller.signal.aborted) setDocumentData(data);
    }).catch(reason => failed(reason, controller.signal)).finally(() => {
      if (!controller.signal.aborted) setLoadingContent(false);
    });
    return () => controller.abort();
  }, [project, selectedAccount, selectedCategory, revision, failed]);

  const filteredAccounts = useMemo(() => {
    const query = accountFilter.trim().toLocaleLowerCase();
    const list = query ? accounts.filter(value => value.toLocaleLowerCase().includes(query)) : accounts;
    return sortDesc ? [...list].reverse() : list;
  }, [accounts, accountFilter, sortDesc]);

  useEffect(() => {
    const onKeyDown = (event: KeyboardEvent) => {
      const target = event.target as HTMLElement | null;
      const isEditable = target && (target.tagName === 'INPUT' || target.tagName === 'TEXTAREA' || target.tagName === 'SELECT' || target.isContentEditable);
      if ((event.metaKey || event.ctrlKey) && event.key.toLowerCase() === 'k') {
        event.preventDefault();
        searchInputRef.current?.focus();
        return;
      }
      if (!isEditable && event.key === '/') {
        event.preventDefault();
        searchInputRef.current?.focus();
        return;
      }
      if (!isEditable && (event.key === 'ArrowDown' || event.key === 'ArrowUp') && filteredAccounts.length > 0) {
        event.preventDefault();
        const currentIndex = filteredAccounts.indexOf(selectedAccount);
        const delta = event.key === 'ArrowDown' ? 1 : -1;
        const nextIndex = currentIndex === -1 ? 0 : Math.max(0, Math.min(filteredAccounts.length - 1, currentIndex + delta));
        const nextAccount = filteredAccounts[nextIndex];
        if (nextAccount && nextAccount !== selectedAccount) {
          onSelectAccount(nextAccount);
          onSelectCategory('');
          onClearHighlight();
        }
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [filteredAccounts, selectedAccount, onSelectAccount, onSelectCategory, onClearHighlight]);

  const nodeStats = useMemo(() => documentData ? countNodes(documentData.value) : null, [documentData]);
  const isBusy = loadingAccounts || loadingCategories || loadingContent;
  const nearSizeLimit = Boolean(documentData && documentData.sizeBytes >= 768 * 1024);

  async function copyFullLua() {
    if (!documentData) return;
    const { text } = formatLuaDocument(documentData.value, Number.MAX_SAFE_INTEGER);
    try {
      await window.navigator.clipboard?.writeText(text);
      setCopiedLua(true);
      if (copyTimerRef.current !== undefined) clearTimeout(copyTimerRef.current);
      copyTimerRef.current = setTimeout(() => setCopiedLua(false), 1600);
    } catch { /* Clipboard may be unavailable. */ }
  }

  function downloadLua() {
    if (!documentData || !selectedAccount || !selectedCategory) return;
    const { text } = formatLuaDocument(documentData.value, Number.MAX_SAFE_INTEGER);
    const blob = new Blob([text + '\n'], { type: 'text/plain;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    link.href = url;
    link.download = `${selectedAccount}-${selectedCategory}.lua`.replace(/[/\\:*?"<>|]+/g, '_');
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  }

  return <main className="browser-window">
    <aside className="sidebar-pane" aria-label="Accounts">
      <div className="sidebar-head">
        <div className="sidebar-title">
          <h2>Accounts</h2>
          <span className="count-pill tabular">
            {accountFilter ? `${filteredAccounts.length}/${accounts.length}` : accounts.length}
          </span>
        </div>
        <button
          type="button"
          className={`btn-icon-quiet ${sortDesc ? 'active' : ''}`}
          onClick={() => setSortDesc(value => !value)}
          title={sortDesc ? 'Sorted Z–A (click for A–Z)' : 'Sorted A–Z (click for Z–A)'}
          aria-label={sortDesc ? 'Sort accounts ascending' : 'Sort accounts descending'}
        >
          <SortIcon size={15} />
        </button>
      </div>

      <div className="sidebar-controls">
        <div className="search-well">
          <SearchIcon size={14} className="search-lead" />
          <label className="sr-only" htmlFor="account-search">Filter accounts</label>
          <input
            ref={searchInputRef}
            id="account-search"
            type="text"
            placeholder="Search accounts… (/)"
            value={accountFilter}
            onChange={event => setAccountFilter(event.target.value)}
          />
          {accountFilter && (
            <button type="button" className="search-clear" onClick={() => setAccountFilter('')} aria-label="Clear account search">
              <ClearIcon size={14} />
            </button>
          )}
        </div>

        {categoryNames.length > 0 && (
          <label className="category-filter-wrap">
            <span className="sr-only">Filter accounts by category</span>
            <select
              className="category-filter-select"
              value={categoryFilter}
              onChange={event => setCategoryFilter(event.target.value)}
              aria-label="Filter accounts by category"
            >
              <option value="">All categories</option>
              {categoryNames.map(name => <option key={name} value={name}>Has {name}.ldata</option>)}
            </select>
          </label>
        )}
      </div>

      <div className="account-list" role="listbox" aria-label="Project accounts">
        {loadingAccounts && accounts.length === 0 ? (
          <div className="skeleton-sidebar" role="status" aria-label="Loading accounts">
            <div className="skeleton-account" /><div className="skeleton-account" /><div className="skeleton-account" /><div className="skeleton-account" />
          </div>
        ) : filteredAccounts.length > 0 ? filteredAccounts.map(value => {
          const isSelected = value === selectedAccount;
          return <button
            key={value}
            type="button"
            role="option"
            aria-selected={isSelected}
            title={value}
            className={`account-item ${isSelected ? 'selected' : ''}`}
            onClick={() => {
              if (value !== selectedAccount) {
                onSelectAccount(value);
                onSelectCategory('');
                onClearHighlight();
              }
            }}
          >
            <span className={`avatar tone-${avatarTone(value)}`}>{Array.from(value)[0]?.toLocaleUpperCase()}</span>
            <span className="account-name">{value}</span>
          </button>;
        }) : (
          <div className="sidebar-empty" role="status">
            <p>{accounts.length > 0 || categoryFilter ? 'No matching accounts.' : 'No accounts yet. The first client write will create one.'}</p>
            {(accountFilter || categoryFilter) && (
              <button type="button" className="btn-ghost btn-xs" onClick={() => { setAccountFilter(''); setCategoryFilter(''); }}>
                Clear filters
              </button>
            )}
          </div>
        )}
      </div>
    </aside>

    <section className="inspector-pane" aria-label="Category data inspector">
      <div className="inspector-head">
        <div className="inspector-identity">
          <div className="breadcrumb">
            <span className="crumb-account" title={selectedAccount || ''}>{selectedAccount || 'No account selected'}</span>
            {selectedCategory && <>
              <ChevronRightIcon size={14} className="crumb-sep" />
              <span className="crumb-file">{selectedCategory}.ldata</span>
            </>}
          </div>
          {documentData && nodeStats && <div className="file-meta-row">
            <span className={`meta-pill tabular ${nearSizeLimit ? 'meta-warn' : ''}`} title="Category file size (1 MiB limit)">
              {formatBytes(documentData.sizeBytes)} / 1 MB
            </span>
            <span className="meta-pill tabular">{nodeStats.topLevel} {nodeStats.topLevel === 1 ? 'field' : 'fields'}</span>
            <span className="meta-pill">Updated {formatTimestamp(documentData.updatedAt)}</span>
          </div>}
        </div>

        <div className="inspector-actions">
          <div className="segmented segmented-sm" role="tablist" aria-label="Data view mode">
            <button
              type="button"
              role="tab"
              aria-selected={viewMode === 'tree'}
              className={viewMode === 'tree' ? 'active' : ''}
              onClick={() => setViewMode('tree')}
            >
              <TreeIcon size={14} /><span>Tree</span>
            </button>
            <button
              type="button"
              role="tab"
              aria-selected={viewMode === 'raw'}
              className={viewMode === 'raw' ? 'active' : ''}
              onClick={() => setViewMode('raw')}
            >
              <CodeIcon size={14} /><span>Lua</span>
            </button>
          </div>

          <button type="button" className="btn-secondary btn-sm" onClick={onRefresh} disabled={isBusy} title="Refresh data (R)">
            <RefreshIcon size={14} className={isBusy ? 'spin' : ''} /><span>Refresh</span>
          </button>
        </div>
      </div>

      {categories.length > 0 && (
        <div className="category-strip" role="tablist" aria-label="Category files">
          {categories.map(value => (
            <button
              key={value}
              type="button"
              role="tab"
              aria-selected={value === selectedCategory}
              title={`${value}.ldata`}
              className={`category-tab ${value === selectedCategory ? 'active' : ''}`}
              onClick={() => { onSelectCategory(value); onClearHighlight(); }}
            >
              <FileIcon size={13} />
              <span>{value}<em className="tab-ext">.ldata</em></span>
            </button>
          ))}
        </div>
      )}

      {error && <div role="alert" className="alert-banner inspector-alert"><AlertIcon size={16} /><span>{error}</span></div>}

      {documentData && <div className="inspector-subbar">
        {viewMode === 'tree' ? <>
          <div className="search-well subbar-search">
            <SearchIcon size={13} className="search-lead" />
            <label className="sr-only" htmlFor="field-filter">Filter fields in file</label>
            <input
              id="field-filter"
              type="text"
              placeholder="Filter keys or values in file…"
              value={fieldFilter}
              onChange={event => setFieldFilter(event.target.value)}
            />
            {fieldFilter && (
              <button type="button" className="search-clear" onClick={() => setFieldFilter('')} aria-label="Clear field filter">
                <ClearIcon size={13} />
              </button>
            )}
          </div>
          <div className="type-pills" role="group" aria-label="Filter by Lua type">
            {TYPE_FILTERS.map(item => (
              <button
                key={item.id}
                type="button"
                className={`type-pill ${typeFilter === item.id ? 'active' : ''}`}
                aria-pressed={typeFilter === item.id}
                onClick={() => setTypeFilter(item.id)}
              >
                {item.label}
              </button>
            ))}
          </div>
          <div className="subbar-tools">
            <button
              type="button"
              className="btn-ghost btn-xs"
              onClick={() => setExpandCommand(current => ({ mode: 'expand', nonce: (current?.nonce ?? 0) + 1 }))}
              title="Expand visible nested tables"
            >
              <ExpandAllIcon size={13} /><span>Expand</span>
            </button>
            <button
              type="button"
              className="btn-ghost btn-xs"
              onClick={() => setExpandCommand(current => ({ mode: 'collapse', nonce: (current?.nonce ?? 0) + 1 }))}
              title="Collapse nested tables to root"
            >
              <CollapseAllIcon size={13} /><span>Collapse</span>
            </button>
          </div>
        </> : <>
          <span className="subbar-caption">Read-only formatted Lua representation</span>
          <div className="subbar-tools">
            <button type="button" className="btn-ghost btn-xs" onClick={() => void copyFullLua()}>
              {copiedLua ? <CheckIcon size={13} /> : <CopyIcon size={13} />}<span>{copiedLua ? 'Copied Lua' : 'Copy Lua'}</span>
            </button>
            <button type="button" className="btn-secondary btn-xs" onClick={downloadLua}>
              <DownloadIcon size={13} /><span>Download .lua</span>
            </button>
          </div>
        </>}
      </div>}

      {highlightPath && highlightPath.length > 0 && documentData && (
        <div className="focus-bar" role="status">
          <span>Focused path: <code>{formatPath(highlightPath)}</code></span>
          <button type="button" className="btn-ghost btn-xs" onClick={onClearHighlight}>Clear</button>
        </div>
      )}

      {documentData ? (
        viewMode === 'tree'
          ? <LuaDataTree
            key={`${selectedAccount}/${selectedCategory}/${revision}`}
            value={documentData.value}
            filterText={fieldFilter}
            typeFilter={typeFilter}
            expandCommand={expandCommand}
            highlightPath={highlightPath}
          />
          : <RawLuaView value={documentData.value} />
      ) : loadingContent || loadingCategories ? (
        <div className="skeleton-content" role="status" aria-label="Reading category file">
          <div className="skeleton-line w-40" />
          <div className="skeleton-line w-70" />
          <div className="skeleton-line w-55" />
          <div className="skeleton-line w-65" />
          <div className="skeleton-line w-35" />
        </div>
      ) : (
        <div className="empty-state" role="status">
          <div className="empty-icon"><FolderIcon size={24} /></div>
          <h3>{selectedAccount ? (categories.length === 0 ? 'No category files' : 'Select a category file') : 'No account selected'}</h3>
          <p>{selectedAccount ? 'Category .ldata dictionaries for this account will appear here.' : 'Choose an account from the sidebar to browse its stored Lua data.'}</p>
        </div>
      )}
    </section>
  </main>;
}
