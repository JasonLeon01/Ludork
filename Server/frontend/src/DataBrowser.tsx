import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { PageControls } from './PageControls.tsx';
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
  highlightField?: string;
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

function usePages(scope: string, onChange?: () => void) {
  const [state, setState] = useState<{scope: string; cursors: string[]}>({scope, cursors: []});
  if (state.scope !== scope) setState({ scope, cursors: [] });
  const cursors = state.scope === scope ? state.cursors : [];
  const move = (items: string[]): void => { onChange?.(); setState({ scope, cursors: items }); };
  return {
    after: cursors.at(-1),
    controls: {
      page: cursors.length + 1,
      onNext: (cursor: string) => move([...cursors, cursor]),
      onPrevious: () => move(cursors.slice(0, -1))
    }
  };
}

export function DataBrowser({
  project,
  categoryNames,
  selectedAccount,
  selectedCategory,
  highlightPath,
  highlightField,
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

  const resetCategory = () => { onSelectCategory(''); onClearHighlight(); };
  const resetAccount = () => { onSelectAccount(''); resetCategory(); };
  const accountPages = usePages(JSON.stringify([project, categoryFilter, accountFilter, sortDesc]), resetAccount);
  const categoryPages = usePages(JSON.stringify([project, selectedAccount]), resetCategory);
  const fieldPages = usePages(JSON.stringify([project, selectedAccount, selectedCategory, highlightField]));
  const [accountNext, setAccountNext] = useState<string | null>(null);
  const [categoryNext, setCategoryNext] = useState<string | null>(null);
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
    const qs = queryString({ category: categoryFilter, q: accountFilter.trim(), after: accountPages.after, order: sortDesc ? 'desc' : undefined });
    void requestJson<{ accounts: string[]; nextCursor: string | null }>(project, `/accounts${qs}`, { signal: controller.signal }).then(data => {
      if (controller.signal.aborted) return;
      const next = data.accounts;
      setAccounts(next);
      setAccountNext(data.nextCursor);
      if (!selectionRef.current.account) {
        onSelectAccount(next[0] ?? '');
        onSelectCategory('');
      }
    }).catch(reason => failed(reason, controller.signal)).finally(() => {
      if (!controller.signal.aborted) setLoadingAccounts(false);
    });
    return () => controller.abort();
  }, [project, categoryFilter, accountFilter, sortDesc, accountPages.after, revision, failed, onSelectAccount, onSelectCategory]);

  useEffect(() => {
    setCategories([]);
    setDocumentData(null);
    if (!selectedAccount) { setLoadingCategories(false); return; }
    const controller = new AbortController();
    setLoadingCategories(true);
    setError('');
    void requestJson<{ categories: string[]; nextCursor: string | null }>(project, `/accounts/${segment(selectedAccount)}/categories${queryString({ after: categoryPages.after, limit: 20 })}`, { signal: controller.signal }).then(data => {
      if (controller.signal.aborted) return;
      const next = data.categories;
      setCategories(next);
      setCategoryNext(data.nextCursor);
      const currentCategory = selectionRef.current.category;
      if (!currentCategory) {
        const preferred = selectionRef.current.categoryFilter;
        onSelectCategory(preferred && !categoryPages.after ? preferred : (next[0] ?? ''));
      }
    }).catch(reason => failed(reason, controller.signal)).finally(() => {
      if (!controller.signal.aborted) setLoadingCategories(false);
    });
    return () => controller.abort();
  }, [project, selectedAccount, categoryPages.after, revision, failed, onSelectCategory]);

  useEffect(() => {
    setDocumentData(null);
    setExpandCommand(null);
    if (!selectedAccount || !selectedCategory) { setLoadingContent(false); return; }
    const controller = new AbortController();
    setLoadingContent(true);
    setError('');
    void requestJson<CategoryDocumentResponse>(
      project,
      `/accounts/${segment(selectedAccount)}/categories/${segment(selectedCategory)}${queryString({ after: fieldPages.after, field: highlightField })}`,
      { signal: controller.signal }
    ).then(data => {
      if (!controller.signal.aborted) setDocumentData(data);
    }).catch(reason => failed(reason, controller.signal)).finally(() => {
      if (!controller.signal.aborted) setLoadingContent(false);
    });
    return () => controller.abort();
  }, [project, selectedAccount, selectedCategory, fieldPages.after, highlightField, revision, failed]);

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
      if (!isEditable && (event.key === 'ArrowDown' || event.key === 'ArrowUp') && accounts.length > 0) {
        event.preventDefault();
        const currentIndex = accounts.indexOf(selectedAccount);
        const delta = event.key === 'ArrowDown' ? 1 : -1;
        const nextIndex = currentIndex === -1 ? 0 : Math.max(0, Math.min(accounts.length - 1, currentIndex + delta));
        const nextAccount = accounts[nextIndex];
        if (nextAccount && nextAccount !== selectedAccount) {
          onSelectAccount(nextAccount);
          onSelectCategory('');
          onClearHighlight();
        }
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [accounts, selectedAccount, onSelectAccount, onSelectCategory, onClearHighlight]);

  const nodeStats = useMemo(() => documentData ? countNodes(documentData.value) : null, [documentData]);
  const isBusy = loadingAccounts || loadingCategories || loadingContent;

  async function copyPage() {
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
    link.download = `${selectedAccount}-${selectedCategory}-page-${fieldPages.controls.page}.lua`.replace(/[/\\:*?"<>|]+/g, '_');
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  }

  return <main className="browser-window">
    <aside className="sidebar-pane" aria-label="Accounts">
      <div className="sidebar-head">
        <div className="sidebar-title">
          <h2>Accounts</h2>
          <span className="count-pill tabular">
            {accounts.length}{accountNext && '+'}
          </span>
        </div>
        <button
          type="button"
          className={`btn-icon-quiet ${sortDesc ? 'active' : ''}`}
          onClick={() => { resetAccount(); setSortDesc(value => !value); }}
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
            maxLength={128}
            onChange={event => { resetAccount(); setAccountFilter(event.target.value); }}
          />
          {accountFilter && (
            <button type="button" className="search-clear" onClick={() => { resetAccount(); setAccountFilter(''); }} aria-label="Clear account search">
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
              onChange={event => { resetAccount(); setCategoryFilter(event.target.value); }}
              aria-label="Filter accounts by category"
            >
              <option value="">All categories</option>
              {categoryNames.map(name => <option key={name} value={name}>Has {name}</option>)}
            </select>
          </label>
        )}
      </div>

      <div className="account-list" role="listbox" aria-label="Project accounts">
        {loadingAccounts && accounts.length === 0 ? (
          <div className="skeleton-sidebar" role="status" aria-label="Loading accounts">
            <div className="skeleton-account" /><div className="skeleton-account" /><div className="skeleton-account" /><div className="skeleton-account" />
          </div>
        ) : accounts.length > 0 ? accounts.map(value => {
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
            <p>{accountFilter || categoryFilter ? 'No matching accounts.' : 'No accounts yet. The first server write will create one.'}</p>
            {(accountFilter || categoryFilter) && (
              <button type="button" className="btn-ghost btn-xs" onClick={() => { setAccountFilter(''); setCategoryFilter(''); }}>
                Clear filters
              </button>
            )}
          </div>
        )}
      </div>
      <PageControls label="accounts" {...accountPages.controls} loading={loadingAccounts} next={accountNext} />
    </aside>

    <section className="inspector-pane" aria-label="Category data inspector">
      <div className="inspector-head">
        <div className="inspector-identity">
          <div className="breadcrumb">
            <span className="crumb-account" title={selectedAccount || ''}>{selectedAccount || 'No account selected'}</span>
            {selectedCategory && <>
              <ChevronRightIcon size={14} className="crumb-sep" />
              <span className="crumb-file">{selectedCategory}</span>
            </>}
          </div>
          {documentData && nodeStats && <div className="file-meta-row">
            <span className="meta-pill tabular" title="Total encoded field size">{formatBytes(documentData.sizeBytes)}</span>
            <span className="meta-pill tabular">{nodeStats.topLevel} of {documentData.fieldCount} {documentData.fieldCount === 1 ? 'field' : 'fields'}</span>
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
        <div className="category-strip" role="tablist" aria-label="Categories">
          <PageControls label="categories" {...categoryPages.controls} loading={loadingCategories} next={categoryNext} />
          {categories.map(value => (
            <button
              key={value}
              type="button"
              role="tab"
              aria-selected={value === selectedCategory}
              title={value}
              className={`category-tab ${value === selectedCategory ? 'active' : ''}`}
              onClick={() => { onSelectCategory(value); onClearHighlight(); }}
            >
              <FileIcon size={13} />
              <span>{value}</span>
            </button>
          ))}
        </div>
      )}

      {error && <div role="alert" className="alert-banner inspector-alert"><AlertIcon size={16} /><span>{error}</span></div>}

      {documentData && <div className="inspector-subbar">
        {viewMode === 'tree' ? <>
          <div className="search-well subbar-search">
            <SearchIcon size={13} className="search-lead" />
            <label className="sr-only" htmlFor="field-filter">Filter fields on this page</label>
            <input
              id="field-filter"
              type="text"
              placeholder="Filter this page…"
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
          <span className="subbar-caption">Read-only Lua for this page</span>
          <div className="subbar-tools">
            <button type="button" className="btn-ghost btn-xs" onClick={() => void copyPage()}>
              {copiedLua ? <CheckIcon size={13} /> : <CopyIcon size={13} />}<span>{copiedLua ? 'Copied Lua' : 'Copy page'}</span>
            </button>
            <button type="button" className="btn-secondary btn-xs" onClick={downloadLua}>
              <DownloadIcon size={13} /><span>Download page</span>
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
        <div className="skeleton-content" role="status" aria-label="Reading category">
          <div className="skeleton-line w-40" />
          <div className="skeleton-line w-70" />
          <div className="skeleton-line w-55" />
          <div className="skeleton-line w-65" />
          <div className="skeleton-line w-35" />
        </div>
      ) : (
        <div className="empty-state" role="status">
          <div className="empty-icon"><FolderIcon size={24} /></div>
          <h3>{selectedAccount ? (categories.length === 0 ? 'No categories' : 'Select a category') : 'No account selected'}</h3>
          <p>{selectedAccount ? 'Categories for this account will appear here.' : 'Choose an account from the sidebar to browse its stored Lua data.'}</p>
        </div>
      )}
      <PageControls label="fields" {...fieldPages.controls} loading={loadingContent} next={documentData?.nextCursor ?? null} />
    </section>
  </main>;
}
