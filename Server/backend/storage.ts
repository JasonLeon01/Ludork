import { lstat, mkdir, readFile, readdir, rename, unlink, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { randomInt, randomUUID } from 'node:crypto';
import { ApiError, systemCode } from './errors.ts';
import { decodeName, encodeName, identifier } from './identity.ts';
import { recordValue, textValue, validateWire } from './wire.ts';
import type { WireValue } from './wire.ts';

const maxDataBytes = 1024 * 1024;
const maxSummaryAccounts = 500;
const maxSummaryMs = 500;
const maxSearchFiles = 500;
const maxSearchMs = 1_500;
const maxSearchLimit = 200;

export interface CategoryDocument {
  value: WireValue;
  sizeBytes: number;
  updatedAt: string;
}

export interface ProjectStorageSummary {
  accountCount: number;
  categoryNames: string[];
  categoryScanTruncated: boolean;
}

export interface StorageSearchOptions {
  query?: string;
  account?: string;
  category?: string;
  field?: string;
  valueType?: WireValue[0];
  limit: number;
}

export interface StorageSearchMatch {
  account: string;
  category: string;
  path: string[];
  key: WireValue;
  value: WireValue;
  valueType: WireValue[0];
  entryCount?: number;
}

export interface StorageSearchResult {
  matches: StorageSearchMatch[];
  scannedAccounts: number;
  scannedFiles: number;
  skippedFiles: number;
  truncated: boolean;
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

export class Storage {
  private readonly root: string;
  private readonly pending = new Map<string, Promise<void>>();
  constructor(root: string) { this.root = root; }
  private accountPath(project: string, account: string): string { return join(this.root, encodeName(project), encodeName(account)); }
  private filePath(project: string, account: string, category: string): string { return join(this.accountPath(project, account), `${encodeName(category)}.ldata`); }

  async accountExists(project: string, account: string): Promise<boolean> {
    try { if ((await lstat(this.accountPath(project, account))).isDirectory()) return true; }
    catch (error) { if (systemCode(error) === 'ENOENT') return false; }
    throw new ApiError(500, 'StorageFailure', 'The account directory could not be inspected.');
  }

  private async readDocument(path: string): Promise<{ fields: Map<string, WireValue>; sizeBytes: number; updatedAt: string } | null> {
    try {
      const info = await lstat(path);
      if (!info.isFile()) throw new Error('Invalid category path.');
      if (info.size > maxDataBytes) throw new Error('Oversized data file.');
      const bytes = await readFile(path);
      if (bytes.length > maxDataBytes) throw new Error('Oversized data file.');
      const document: unknown = JSON.parse(bytes.toString('utf8'));
      if (!document || typeof document !== 'object' || !('version' in document) || document.version !== 1 || !('data' in document)) throw new Error('Invalid data file.');
      const data = validateWire(document.data);
      if (data[0] !== 'table') throw new Error('A category must be a table.');
      return {
        fields: new Map(data[1].map(([key, value]) => [identifier(textValue(key, 'Field'), 'Field'), value])),
        sizeBytes: bytes.length,
        updatedAt: info.mtime.toISOString()
      };
    } catch (error) {
      if (systemCode(error) === 'ENOENT') return null;
      throw new ApiError(500, 'StorageFailure', 'The category file could not be read.');
    }
  }

  private async readFile(path: string): Promise<Map<string, WireValue> | null> {
    const document = await this.readDocument(path);
    return document === null ? null : document.fields;
  }

  async readCategory(project: string, account: string, category: string): Promise<CategoryDocument | null> {
    const document = await this.readDocument(this.filePath(project, account, category));
    if (document === null) return null;
    return { value: recordValue(Object.fromEntries(document.fields)), sizeBytes: document.sizeBytes, updatedAt: document.updatedAt };
  }

  async readField(project: string, account: string, category: string, field: string): Promise<{ found: boolean; value: WireValue }> {
    const data = await this.readFile(this.filePath(project, account, category));
    return { found: data?.has(field) ?? false, value: data?.get(field) ?? ['nil'] };
  }

  async listFields(project: string, account: string, category: string, before: string | undefined, limit: number): Promise<{ entries: { key: string; value: WireValue }[]; nextCursor: string | null }> {
    const data = await this.readFile(this.filePath(project, account, category));
    if (data === null) return { entries: [], nextCursor: null };
    const beforeBytes = before === undefined ? undefined : Buffer.from(before, 'utf8');
    const keys = [...data.keys()].map(key => ({ key, bytes: Buffer.from(key, 'utf8') }))
      .filter(item => beforeBytes === undefined || Buffer.compare(item.bytes, beforeBytes) < 0)
      .sort((left, right) => Buffer.compare(right.bytes, left.bytes));
    const entries = keys.slice(0, limit).map(item => ({ key: item.key, value: data.get(item.key)! }));
    return { entries, nextCursor: keys.length > limit ? entries.at(-1)!.key : null };
  }

  async listAccounts(project: string, category: string | undefined, sampleCount: bigint): Promise<string[]> {
    const eligible: string[] = [];
    for (const account of await this.accounts(project)) {
      if (category !== undefined) {
        try { if (!(await lstat(this.filePath(project, account, category))).isFile()) throw new Error('Invalid category path.'); }
        catch (error) {
          if (systemCode(error) === 'ENOENT') continue;
          throw new ApiError(500, 'StorageFailure', 'The category file could not be inspected.');
        }
      }
      eligible.push(account);
    }
    if (sampleCount === 0n) return eligible.sort((left, right) => Buffer.compare(Buffer.from(left, 'utf8'), Buffer.from(right, 'utf8')));
    const count = sampleCount > BigInt(eligible.length) ? eligible.length : Number(sampleCount);
    for (let index = 0; index < count; ++index) {
      const selected = randomInt(index, eligible.length);
      [eligible[index], eligible[selected]] = [eligible[selected], eligible[index]];
    }
    return eligible.slice(0, count);
  }

  async writeField(project: string, account: string, category: string, field: string, value: WireValue): Promise<void> {
    const path = this.filePath(project, account, category);
    const previous = this.pending.get(path) ?? Promise.resolve();
    const update = previous.then(async () => {
      const data = await this.readFile(path) ?? new Map<string, WireValue>();
      if (value[0] === 'nil') data.delete(field); else data.set(field, value);
      const text = JSON.stringify({ version: 1, data: validateWire(recordValue(Object.fromEntries(data))) }) + '\n';
      if (Buffer.byteLength(text, 'utf8') > maxDataBytes) throw new ApiError(400, 'InvalidArgument', 'A category file cannot exceed 1 MiB.');
      const directory = this.accountPath(project, account);
      const temporary = join(directory, `.${randomUUID()}.tmp`);
      try {
        await mkdir(directory, { recursive: true });
        await writeFile(temporary, text, { mode: 0o600, flag: 'wx' });
        await rename(temporary, path);
      } catch { throw new ApiError(500, 'StorageFailure', 'The category file could not be saved.'); }
      finally { await unlink(temporary).catch(() => undefined); }
    });
    const settled = update.catch(() => undefined);
    this.pending.set(path, settled);
    try { await update; }
    finally { if (this.pending.get(path) === settled) this.pending.delete(path); }
  }

  private async names(directory: string, files: boolean): Promise<string[]> {
    try {
      const entries = await readdir(directory, { withFileTypes: true });
      return entries.flatMap(entry => {
        if (files ? !entry.isFile() || !entry.name.endsWith('.ldata') : !entry.isDirectory()) return [];
        const name = decodeName(files ? entry.name.slice(0, -6) : entry.name);
        return name === null ? [] : [name];
      }).sort((left, right) => Buffer.compare(Buffer.from(left), Buffer.from(right)));
    } catch (error) {
      if (systemCode(error) === 'ENOENT') return [];
      throw new ApiError(500, 'StorageFailure', 'The data directory could not be listed.');
    }
  }

  async accounts(project: string): Promise<string[]> { return this.names(join(this.root, encodeName(project)), false); }
  async categories(project: string, account: string): Promise<string[]> { return this.names(this.accountPath(project, account), true); }

  async summarizeProject(project: string): Promise<ProjectStorageSummary> {
    const accountList = await this.accounts(project);
    const categories = new Set<string>();
    const deadline = Date.now() + maxSummaryMs;
    let truncated = false;
    for (let index = 0; index < accountList.length; ++index) {
      if (index >= maxSummaryAccounts || Date.now() > deadline) { truncated = true; break; }
      for (const name of await this.categories(project, accountList[index])) categories.add(name);
    }
    const categoryNames = [...categories].sort((left, right) => Buffer.compare(Buffer.from(left), Buffer.from(right)));
    return { accountCount: accountList.length, categoryNames, categoryScanTruncated: truncated };
  }

  async search(project: string, options: StorageSearchOptions): Promise<StorageSearchResult> {
    const limit = Math.max(1, Math.min(maxSearchLimit, options.limit));
    const queryLower = options.query?.trim().toLocaleLowerCase() ?? '';
    const accountLower = options.account?.trim().toLocaleLowerCase() ?? '';
    const categoryLower = options.category?.trim().toLocaleLowerCase() ?? '';
    const fieldLower = options.field?.trim().toLocaleLowerCase() ?? '';
    const valueType = options.valueType;
    const recursive = Boolean(queryLower || fieldLower || valueType);

    const matches: StorageSearchMatch[] = [];
    const deadline = Date.now() + maxSearchMs;
    let scannedAccounts = 0;
    let scannedFiles = 0;
    let skippedFiles = 0;
    let truncated = false;

    const allAccounts = await this.accounts(project);
    for (const account of allAccounts) {
      if (accountLower && !account.toLocaleLowerCase().includes(accountLower)) continue;
      if (matches.length >= limit || scannedFiles >= maxSearchFiles || Date.now() > deadline) { truncated = true; break; }
      ++scannedAccounts;
      const categoryList = await this.categories(project, account);
      for (const category of categoryList) {
        if (categoryLower && !category.toLocaleLowerCase().includes(categoryLower)) continue;
        if (matches.length >= limit || scannedFiles >= maxSearchFiles || Date.now() > deadline) { truncated = true; break; }
        ++scannedFiles;
        let document: { fields: Map<string, WireValue>; sizeBytes: number; updatedAt: string } | null;
        try { document = await this.readDocument(this.filePath(project, account, category)); }
        catch { ++skippedFiles; continue; }
        if (document === null) continue;
        const rootTable = recordValue(Object.fromEntries(document.fields));
        const visit = (entries: [WireValue, WireValue][], prefix: string[], depth: number): void => {
          for (const [key, value] of entries) {
            if (matches.length >= limit) { truncated = true; return; }
            const keyToken = formatScalarToken(key);
            const path = [...prefix, keyToken];
            const keyText = searchableScalarText(key).toLocaleLowerCase();
            const pathText = path.join(' ').toLocaleLowerCase();
            const scalarText = value[0] === 'table' ? '' : searchableScalarText(value).toLocaleLowerCase();

            const typeOk = !valueType || value[0] === valueType;
            const fieldOk = !fieldLower || keyText.includes(fieldLower) || pathText.includes(fieldLower);
            const queryOk = !queryLower || keyText.includes(queryLower) || scalarText.includes(queryLower);

            if (typeOk && fieldOk && queryOk && (recursive || depth === 0)) {
              matches.push({
                account,
                category,
                path,
                key,
                value: value[0] === 'table' ? ['table', []] : value,
                valueType: value[0],
                ...(value[0] === 'table' ? { entryCount: value[1].length } : {})
              });
            }
            if (recursive && value[0] === 'table' && matches.length < limit) visit(value[1], path, depth + 1);
          }
        };
        if (rootTable[0] === 'table') visit(rootTable[1], [], 0);
      }
      if (truncated) break;
    }

    return { matches, scannedAccounts, scannedFiles, skippedFiles, truncated };
  }
}
