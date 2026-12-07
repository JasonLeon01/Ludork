import { useEffect, useMemo, useRef, useState } from 'react';
import type { WireValue } from '../../backend/wire.ts';
import { CheckIcon, ChevronRightIcon, CopyIcon } from './Icons.tsx';
import { decodeDisplayString, formatLuaDocument, formatPath, formatScalar, matchesTypeFilter } from './luaFormat.ts';
import type { ValueTypeFilter } from './luaFormat.ts';

export interface ExpandCommand {
  mode: 'expand' | 'collapse';
  nonce: number;
}

function samePath(left: readonly string[], right: readonly string[]): boolean {
  return left.length === right.length && left.every((segment, index) => segment === right[index]);
}

function isStrictPrefix(prefix: readonly string[], target: readonly string[]): boolean {
  return prefix.length < target.length && prefix.every((segment, index) => segment === target[index]);
}

function nodeMatchesQuery(key: WireValue | undefined, value: WireValue, queryLower: string, typeFilter: ValueTypeFilter): boolean {
  const typeOk = matchesTypeFilter(value, typeFilter);
  if (!typeOk) return false;
  if (!queryLower) return true;
  if (key) {
    const keyRaw = (key[0] === 'string' ? decodeDisplayString(key[1]) : formatScalar(key)).toLocaleLowerCase();
    if (keyRaw.includes(queryLower)) return true;
  }
  if (value[0] !== 'table') {
    const scalarRaw = (value[0] === 'string' ? decodeDisplayString(value[1]) : formatScalar(value)).toLocaleLowerCase();
    if (scalarRaw.includes(queryLower)) return true;
  }
  return false;
}

function subtreeHasMatch(key: WireValue | undefined, value: WireValue, queryLower: string, typeFilter: ValueTypeFilter): boolean {
  if (nodeMatchesQuery(key, value, queryLower, typeFilter)) return true;
  if (value[0] === 'table') {
    for (const [childKey, childValue] of value[1]) {
      if (subtreeHasMatch(childKey, childValue, queryLower, typeFilter)) return true;
    }
  }
  return false;
}

function CopyButton({ text, label }: { text: string; label: string }) {
  const [copied, setCopied] = useState(false);
  const timer = useRef<ReturnType<typeof setTimeout> | undefined>(undefined);

  useEffect(() => () => { if (timer.current !== undefined) clearTimeout(timer.current); }, []);

  async function copy() {
    try {
      await window.navigator.clipboard?.writeText(text);
      setCopied(true);
      if (timer.current !== undefined) clearTimeout(timer.current);
      timer.current = setTimeout(() => setCopied(false), 1400);
    } catch { /* Clipboard may be unavailable on non-secure origins. */ }
  }

  return <button
    type="button"
    className={`lua-copy ${copied ? 'copied' : ''}`}
    onClick={event => { event.stopPropagation(); void copy(); }}
    title={copied ? 'Copied' : label}
    aria-label={copied ? 'Copied' : label}
  >
    {copied ? <CheckIcon size={13} /> : <CopyIcon size={13} />}
  </button>;
}

interface LuaValueProps {
  value: WireValue;
  keyValue?: WireValue;
  path: string[];
  depth: number;
  root?: boolean;
  queryLower: string;
  typeFilter: ValueTypeFilter;
  expandCommand: ExpandCommand | null;
  highlightPath: readonly string[] | null;
}

function LuaValue({ value, keyValue, path, depth, root = false, queryLower, typeFilter, expandCommand, highlightPath }: LuaValueProps) {
  const filtering = Boolean(queryLower) || typeFilter !== 'all';
  const isTarget = Boolean(highlightPath && path.length > 0 && samePath(path, highlightPath));
  const shouldOpenForTarget = Boolean(highlightPath && (root || isStrictPrefix(path, highlightPath)));
  const [expanded, setExpanded] = useState(root || shouldOpenForTarget);
  const [visible, setVisible] = useState(100);
  const rowRef = useRef<HTMLDivElement | null>(null);
  const summaryRef = useRef<HTMLElement | null>(null);

  useEffect(() => {
    if (!expandCommand) return;
    if (expandCommand.mode === 'expand') setExpanded(depth < 6);
    else setExpanded(root);
  }, [expandCommand, depth, root]);

  useEffect(() => {
    if (shouldOpenForTarget) setExpanded(true);
  }, [shouldOpenForTarget]);

  useEffect(() => {
    if (!isTarget) return;
    const node = rowRef.current ?? summaryRef.current;
    node?.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
  }, [isTarget]);

  const keyToken = keyValue ? formatScalar(keyValue) : '';
  const pathText = formatPath(path);
  const directMatch = !root && filtering && nodeMatchesQuery(keyValue, value, queryLower, typeFilter);

  if (value[0] !== 'table') {
    const formatted = formatScalar(value);
    return <div ref={rowRef} className={`lua-field ${isTarget ? 'lua-target' : ''} ${directMatch ? 'lua-match' : ''}`}>
      <div className="lua-field-main">
        {keyValue && <span className="lua-key-wrap"><span className="lua-punct">[</span><span className={`lua-key lua-val-${keyValue[0]}`}>{keyToken}</span><span className="lua-punct">] = </span></span>}
        <code className={`lua-scalar lua-val-${value[0]}`}>{formatted}</code>
      </div>
      <div className="lua-field-meta">
        <CopyButton text={formatted} label="Copy value" />
        {pathText && <CopyButton text={pathText} label={`Copy path ${pathText}`} />}
        <span className={`lua-type lua-type-${value[0]}`}>{value[0]}</span>
      </div>
    </div>;
  }

  const allEntries = value[1];
  const filteredEntries = filtering
    ? allEntries.filter(([childKey, childValue]) => subtreeHasMatch(childKey, childValue, queryLower, typeFilter))
    : allEntries;
  const openState = filtering ? true : expanded;

  return <details
    className={`lua-table ${root ? 'lua-table-root' : ''}`}
    open={openState}
    onToggle={event => { if (!filtering) setExpanded(event.currentTarget.open); }}
  >
    <summary ref={summaryRef} className={`lua-summary ${isTarget ? 'lua-target' : ''} ${directMatch ? 'lua-match' : ''}`}>
      <div className="lua-field-main">
        <ChevronRightIcon size={14} className="lua-chevron" />
        {keyValue && <span className="lua-key-wrap"><span className="lua-punct">[</span><span className={`lua-key lua-val-${keyValue[0]}`}>{keyToken}</span><span className="lua-punct">] = </span></span>}
        <span className="lua-punct">{'{'}</span>
        <span className="lua-count">{allEntries.length} {allEntries.length === 1 ? 'entry' : 'entries'}</span>
        <span className="lua-punct">{'}'}</span>
      </div>
      <div className="lua-field-meta">
        {pathText && <CopyButton text={pathText} label={`Copy path ${pathText}`} />}
        <span className="lua-type lua-type-table">table</span>
      </div>
    </summary>
    {openState && <div className="lua-entries">
      {filteredEntries.slice(0, visible).map(([childKey, childValue], index) => {
        const segment = formatScalar(childKey);
        return <LuaValue
          key={`${segment}-${index}`}
          value={childValue}
          keyValue={childKey}
          path={[...path, segment]}
          depth={depth + 1}
          queryLower={queryLower}
          typeFilter={typeFilter}
          expandCommand={expandCommand}
          highlightPath={highlightPath}
        />;
      })}
      {allEntries.length === 0 && <span className="lua-empty">Empty table</span>}
      {allEntries.length > 0 && filteredEntries.length === 0 && <span className="lua-empty">No matching fields in this table.</span>}
      {visible < filteredEntries.length && (
        <button type="button" className="lua-more" onClick={() => setVisible(count => count + 100)}>
          Show next {Math.min(100, filteredEntries.length - visible)} of {filteredEntries.length - visible} remaining entries
        </button>
      )}
    </div>}
  </details>;
}

export function LuaDataTree({
  value,
  filterText = '',
  typeFilter = 'all',
  expandCommand = null,
  highlightPath = null
}: {
  value: WireValue;
  filterText?: string;
  typeFilter?: ValueTypeFilter;
  expandCommand?: ExpandCommand | null;
  highlightPath?: readonly string[] | null;
}) {
  const queryLower = filterText.trim().toLocaleLowerCase();
  const hasAnyMatch = useMemo(() => {
    if (!queryLower && typeFilter === 'all') return true;
    return subtreeHasMatch(undefined, value, queryLower, typeFilter);
  }, [value, queryLower, typeFilter]);

  return <div className="lua-content" aria-label="Lua data tree" tabIndex={0}>
    {hasAnyMatch
      ? <LuaValue
        value={value}
        path={[]}
        depth={0}
        root
        queryLower={queryLower}
        typeFilter={typeFilter}
        expandCommand={expandCommand}
        highlightPath={highlightPath}
      />
      : <div className="lua-no-match" role="status">No fields match the current filter.</div>}
  </div>;
}

export function RawLuaView({ value }: { value: WireValue }) {
  const formatted = useMemo(() => formatLuaDocument(value), [value]);
  const lines = useMemo(() => formatted.text.split('\n'), [formatted.text]);

  return <div className="raw-lua" aria-label="Formatted Lua source" tabIndex={0}>
    {formatted.truncated && <div className="raw-notice">Display limited to the first 4,000 lines. Use Download to inspect the complete file.</div>}
    <pre className="raw-pre">
      {lines.map((line, index) => <div key={index} className="raw-line">
        <span className="raw-lineno" aria-hidden>{index + 1}</span>
        <code className="raw-code">{line || ' '}</code>
      </div>)}
    </pre>
  </div>;
}
