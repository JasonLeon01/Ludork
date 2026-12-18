import { toWire } from './binary.ts';
import { fileWorkers, mapFiles } from './storage-io.ts';
import type { Category, Location } from './storage-index.ts';
import type { StorageProject } from './storage-project.ts';
import type { CategoryDocument, PageOptions, StorageSearchMatch, StorageSearchOptions, StorageSearchResult } from './storage.ts';
import { maxFrameBytes, stringValue } from './wire.ts';
import type { WireValue } from './wire.ts';

function page(category: Category, options: PageOptions, descending = false) {
  const { names, nextCursor } = options.field !== undefined
    ? { names: category.fields.has(options.field) ? [options.field] : [], nextCursor: null }
    : category.names.page(options, descending);
  const items: { key: string; entry: Location }[] = [];
  let bytes = 256;
  for (const key of names) {
    const entry = category.fields.get(key)!;
    if (bytes + entry.length + 128 > maxFrameBytes) return { items, nextCursor: items[items.length - 1].key };
    bytes += entry.length + 128;
    items.push({ key, entry });
  }
  return { items, nextCursor };
}

export async function listFields(project: StorageProject, account: string, category: string, before: string | undefined, limit: number) {
  const current = project.index.get(account, category);
  if (!current) return { entries: [], nextCursor: null };
  const { items, nextCursor } = page(current, { after: before, limit }, true);
  const entries = await mapFiles(items, async ({ key, entry }) => ({ key, value: await project.load(entry) }));
  return { entries, nextCursor };
}

export async function inspectCategory(project: StorageProject, account: string, category: string, options: PageOptions): Promise<CategoryDocument | null> {
  const current = project.index.get(account, category);
  if (!current) return null;
  const { items, nextCursor } = page(current, options);
  const metadata = { sizeBytes: current.size, updatedAt: new Date(current.updated).toISOString(), fieldCount: current.fields.size };
  const values = await mapFiles(items, async item => toWire(await project.load(item.entry)));
  return { ...metadata, nextCursor, value: ['table', items.map(({ key }, i) => [stringValue(key), values[i]])] };
}

function quotedWireString(encoded: string): string {
  const bytes = Buffer.from(encoded, 'base64');
  let text: string;
  try { text = new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(bytes); }
  catch {
    return '"' + Array.from(bytes, byte => byte >= 32 && byte < 127 && byte !== 34 && byte !== 92
      ? String.fromCharCode(byte) : `\\${String(byte).padStart(3, '0')}`).join('') + '"';
  }
  return '"' + Array.from(text, character => {
    if (character === '"' || character === '\\') return '\\' + character;
    const code = character.codePointAt(0)!;
    if (code < 32 || code === 127) return `\\${String(code).padStart(3, '0')}`;
    if (code >= 128 && code <= 159 || code === 0x2028 || code === 0x2029) return `\\u{${code.toString(16)}}`;
    return character;
  }).join('') + '"';
}

function formatScalarToken(value: WireValue): string {
  switch (value[0]) {
    case 'nil': return 'nil';
    case 'bool': return String(value[1]);
    case 'int': return value[1];
    case 'float': return /[.eE]/.test(value[1]) ? value[1] : value[1] + '.0';
    case 'string': return quotedWireString(value[1]);
    case 'table': return '{}';
  }
}

function searchableScalarText(value: WireValue): string {
  if (value[0] === 'string') {
    const bytes = Buffer.from(value[1], 'base64');
    try { return new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(bytes); }
    catch { return quotedWireString(value[1]); }
  }
  return formatScalarToken(value);
}

export async function search(project: StorageProject, options: StorageSearchOptions): Promise<StorageSearchResult> {
  const limit = Math.max(1, Math.min(200, options.limit));
  const query = options.query?.trim().toLowerCase() ?? '';
  const accountFilter = options.account?.trim().toLowerCase() ?? '';
  const categoryFilter = options.category?.trim().toLowerCase() ?? '';
  const field = options.field?.trim().toLowerCase() ?? '';
  const recursive = Boolean(query || field || options.valueType);
  const deadline = performance.now() + 1500;
  const matches: StorageSearchMatch[] = [];
  let truncated = false, scannedAccounts = 0, scannedFiles = 0, bytes = 0;

  // Freeze a bounded read set before any I/O. Later commits can replace index
  // entries without changing the view of this query or waiting for its reads.
  const plan: { account: string; category: string; key: string; entry: Location }[] = [];
  let capped = false;
  outer: for (const account of project.index.names.iterate()) {
    if (performance.now() > deadline) { capped = true; break; }
    if (accountFilter && !account.toLowerCase().includes(accountFilter)) continue;
    ++scannedAccounts;
    for (const category of project.index.categoriesFor(account).iterate()) {
      if (categoryFilter && !category.toLowerCase().includes(categoryFilter)) continue;
      if (scannedFiles >= 500) { capped = true; break outer; }
      ++scannedFiles;
      const group = project.index.get(account, category)!;
      for (const key of group.names.iterate()) {
        const entry = group.fields.get(key)!;
        bytes += entry.length;
        if (plan.length >= 8192 || bytes > 16 * 1024 * 1024) { capped = true; break outer; }
        plan.push({ account, category, key, entry });
      }
    }
  }
  const skipped = new Set<string>();
  for (let i = 0; i < plan.length && !truncated; i += fileWorkers) {
    if (performance.now() > deadline || matches.length >= limit) { truncated = true; break; }
    const slice = plan.slice(i, i + fileWorkers);
    const values = await mapFiles(slice, ({ entry }) => project.load(entry).catch(() => undefined));
    for (const [j, data] of values.entries()) {
      const { account, category, key } = slice[j];
      if (truncated) break;
      if (!data) { skipped.add(account + '\0' + category); continue; }
      const visit = (name: WireValue, value: WireValue, prefix: string[]): void => {
        if (matches.length >= limit || performance.now() >= deadline) { truncated = true; return; }
        const path = [...prefix, formatScalarToken(name)];
        const keyText = (field || query) && searchableScalarText(name).toLowerCase();
        if ((!options.valueType || options.valueType === value[0]) &&
            (!field || keyText.includes(field) || path.join(' ').toLowerCase().includes(field)) &&
            (!query || keyText.includes(query) || (value[0] !== 'table' && searchableScalarText(value).toLowerCase().includes(query)))) {
          matches.push({ account, category, field: key, path, key: name, valueType: value[0], value: value[0] === 'table' ? ['table', []] : value,
            ...(value[0] === 'table' ? { entryCount: value[1].length } : {}) });
        }
        if (recursive && value[0] === 'table') for (const [child, item] of value[1]) {
          visit(child, item, path);
          if (truncated) break;
        }
      };
      visit(stringValue(key), toWire(data), []);
    }
  }
  const skippedFiles = skipped.size;
  return { matches, scannedAccounts, scannedFiles, skippedFiles, truncated: truncated || capped };
}
