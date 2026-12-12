import { lstat, mkdir, readFile, readdir, rename, unlink, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { randomInt, randomUUID } from 'node:crypto';
import { performance } from 'node:perf_hooks';
import { ApiError, systemCode } from './errors.ts';
import { decodeName, encodeName, identifier } from './identity.ts';
import { invalid, recordValue, textValue, validateWire } from './wire.ts';
import type { WireValue } from './wire.ts';
import { disk, fileWorkers, mapFiles } from './storage-io.ts';
import { commitBatch, maxBatchFiles, maxDataBytes, recoverBatches } from './storage-journal.ts';
import { StorageLocks } from './storage-locks.ts';

export const maxBatchFields = 256;
const maxSummaryAccounts = 500;
const maxSummaryMs = 500;
const summaryCacheMs = 1000;
const maxSearchFiles = 500;
const maxSearchMs = 1_500;
const maxSearchLimit = 200;

export interface StorageChange {
  account: string;
  category: string;
  field: string;
  value: WireValue;
}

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
  private readonly projects = new Map<string, StorageLocks>();
  private readonly summaries = new Map<string, { expires: number; result: Promise<ProjectStorageSummary> }>();
  constructor(root: string) { this.root = root; }
  private locks(project: string): StorageLocks {
    let locks = this.projects.get(project);
    if (!locks) { locks = new StorageLocks(); this.projects.set(project, locks); }
    return locks;
  }
  private projectPath(project: string): string { return join(this.root, encodeName(project)); }
  private accountPath(project: string, account: string): string { return join(this.root, encodeName(project), encodeName(account)); }
  private relativePath(account: string, category: string): string { return `${encodeName(account)}/${encodeName(category)}.ldata`; }
  private filePath(project: string, account: string, category: string): string { return join(this.projectPath(project), this.relativePath(account, category)); }

  async recover(projects: string[]): Promise<void> {
    await mapFiles(projects, project => recoverBatches(this.projectPath(project)));
  }

  async accountExists(project: string, account: string, signal?: AbortSignal): Promise<boolean> {
    return this.locks(project).read(() => disk(async () => {
      signal?.throwIfAborted();
      try { if ((await lstat(this.accountPath(project, account))).isDirectory()) return true; }
      catch (error) { if (systemCode(error) === 'ENOENT') return false; }
      throw new ApiError(500, 'StorageFailure', 'The account directory could not be inspected.');
    }));
  }

  private async readDocument(path: string, signal?: AbortSignal): Promise<{ fields: Map<string, WireValue>; sizeBytes: number; updatedAt: string } | null> {
    return disk(async () => {
      signal?.throwIfAborted();
      try {
        const info = await lstat(path);
        if (!info.isFile()) throw new Error('Invalid category path.');
        if (info.size > maxDataBytes) throw new Error('Oversized data file.');
        const bytes = await readFile(path, { signal });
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
        signal?.throwIfAborted();
        if (systemCode(error) === 'ENOENT') return null;
        throw new ApiError(500, 'StorageFailure', 'The category file could not be read.');
      }
    });
  }

  async readCategory(project: string, account: string, category: string): Promise<CategoryDocument | null> {
    const document = await this.locks(project).read(() => this.readDocument(this.filePath(project, account, category)));
    if (document === null) return null;
    return { value: recordValue(Object.fromEntries(document.fields)), sizeBytes: document.sizeBytes, updatedAt: document.updatedAt };
  }

  async readField(project: string, account: string, category: string, field: string, signal?: AbortSignal): Promise<{ found: boolean; value: WireValue }> {
    const data = (await this.locks(project).read(() => this.readDocument(this.filePath(project, account, category), signal)))?.fields;
    return { found: data?.has(field) ?? false, value: data?.get(field) ?? ['nil'] };
  }

  async listFields(project: string, account: string, category: string, before: string | undefined, limit: number, signal?: AbortSignal): Promise<{ entries: { key: string; value: WireValue }[]; nextCursor: string | null }> {
    const data = (await this.locks(project).read(() => this.readDocument(this.filePath(project, account, category), signal)))?.fields;
    if (!data) return { entries: [], nextCursor: null };
    const beforeBytes = before === undefined ? undefined : Buffer.from(before, 'utf8');
    const keys = [...data.keys()].map(key => ({ key, bytes: Buffer.from(key, 'utf8') }))
      .filter(item => beforeBytes === undefined || Buffer.compare(item.bytes, beforeBytes) < 0)
      .sort((left, right) => Buffer.compare(right.bytes, left.bytes));
    const entries = keys.slice(0, limit).map(item => ({ key: item.key, value: data.get(item.key)! }));
    return { entries, nextCursor: keys.length > limit ? entries.at(-1)!.key : null };
  }

  async listAccounts(project: string, category: string | undefined, sampleCount: bigint, signal?: AbortSignal): Promise<string[]> {
    return this.locks(project).read(async () => {
      const accounts = await this.names(this.projectPath(project), false, sampleCount === 0n, signal);
      let eligible = accounts;
      if (category !== undefined) {
        const matches = await mapFiles(accounts, account => disk(async () => {
          signal?.throwIfAborted();
          try {
            if ((await lstat(this.filePath(project, account, category))).isFile()) return true;
          } catch (error) { if (systemCode(error) === 'ENOENT') return false; }
          throw new ApiError(500, 'StorageFailure', 'The category file could not be inspected.');
        }));
        eligible = accounts.filter((_, index) => matches[index]);
      }
      if (sampleCount === 0n) return eligible;
      const count = sampleCount > BigInt(eligible.length) ? eligible.length : Number(sampleCount);
      for (let index = 0; index < count; ++index) {
        const selected = randomInt(index, eligible.length);
        [eligible[index], eligible[selected]] = [eligible[selected], eligible[index]];
      }
      return eligible.slice(0, count);
    });
  }

  private async prepare(path: string, fields: Map<string, WireValue>, signal?: AbortSignal): Promise<string> {
    const data = (await this.readDocument(path, signal))?.fields ?? new Map<string, WireValue>();
    for (const [field, value] of fields) {
      if (value[0] === 'nil') data.delete(field);
      else data.set(field, value);
    }
    const text = JSON.stringify({ version: 1, data: validateWire(recordValue(Object.fromEntries(data))) }) + '\n';
    if (Buffer.byteLength(text) > maxDataBytes) invalid('A category file cannot exceed 1 MiB.');
    return text;
  }

  async writeField(project: string, account: string, category: string, field: string, value: WireValue, signal?: AbortSignal): Promise<void> {
    const key = this.relativePath(account, category);
    const locks = this.locks(project);
    await locks.write([key], () => locks.read(async () => {
      const path = join(this.projectPath(project), key);
      const text = await this.prepare(path, new Map([[field, value]]), signal);
      const directory = this.accountPath(project, account);
      const temporary = join(directory, `.${randomUUID()}.tmp`);
      await disk(async () => {
        signal?.throwIfAborted();
        try {
          await mkdir(directory, { recursive: true });
          await writeFile(temporary, text, { mode: 0o600, flag: 'wx', signal });
          signal?.throwIfAborted();
          await rename(temporary, path);
        } catch {
          await unlink(temporary).catch(() => undefined);
          signal?.throwIfAborted();
          throw new ApiError(500, 'StorageFailure', 'The category file could not be saved.');
        } finally { this.summaries.delete(project); }
      });
    }));
  }

  async writeBatch(project: string, changes: StorageChange[], signal?: AbortSignal): Promise<void> {
    if (!changes.length || changes.length > maxBatchFields) invalid('WriteBatch requires 1–256 field changes.');
    const files = new Map<string, Map<string, WireValue>>();
    for (const change of changes) {
      const key = this.relativePath(identifier(change.account, 'Account'), identifier(change.category, 'Category'));
      const field = identifier(change.field, 'Field');
      let fields = files.get(key);
      if (!fields) {
        if (files.size === maxBatchFiles) invalid('WriteBatch cannot update more than 64 category files.');
        fields = new Map();
        files.set(key, fields);
      }
      if (fields.has(field)) invalid('A batch cannot update the same field twice.');
      fields.set(field, change.value);
    }
    const locks = this.locks(project);
    const paths = [...files.keys()];
    const directory = this.projectPath(project);
    await locks.write(paths, () => commitBatch(directory, locks, paths,
      path => this.prepare(join(directory, path), files.get(path)!, signal),
      () => this.summaries.delete(project), signal));
  }

  private async names(directory: string, files: boolean, sorted = true, signal?: AbortSignal): Promise<string[]> {
    return disk(async () => {
      signal?.throwIfAborted();
      try {
        const entries = await readdir(directory, { withFileTypes: true });
        const names = entries.flatMap(entry => {
          if (files ? !entry.isFile() || !entry.name.endsWith('.ldata') : !entry.isDirectory()) return [];
          return [files ? entry.name.slice(0, -6) : entry.name];
        });
        // Filenames are lowercase hexadecimal. Their lexical order is the original UTF-8 byte order.
        if (sorted) names.sort();
        return names.map(decodeName).filter(name => name !== null);
      } catch (error) {
        if (systemCode(error) === 'ENOENT') return [];
        throw new ApiError(500, 'StorageFailure', 'The data directory could not be listed.');
      }
    });
  }

  async accounts(project: string): Promise<string[]> {
    return this.locks(project).read(() => this.names(this.projectPath(project), false));
  }

  async categories(project: string, account: string): Promise<string[]> {
    return this.locks(project).read(() => this.names(this.accountPath(project, account), true));
  }

  async summarizeProject(project: string): Promise<ProjectStorageSummary> {
    return this.locks(project).read(async () => {
      const cached = this.summaries.get(project);
      if (cached && cached.expires > performance.now()) return cached.result;
      const entry = { expires: Infinity, result: this.scanSummary(project) };
      this.summaries.set(project, entry);
      try {
        const result = await entry.result;
        entry.expires = performance.now() + summaryCacheMs;
        return result;
      } catch (error) {
        if (this.summaries.get(project) === entry) this.summaries.delete(project);
        throw error;
      }
    });
  }

  private async scanSummary(project: string): Promise<ProjectStorageSummary> {
    const accountList = await this.names(this.projectPath(project), false);
    const categories = new Set<string>();
    const deadline = performance.now() + maxSummaryMs;
    let truncated = accountList.length > maxSummaryAccounts;
    await mapFiles(accountList.slice(0, maxSummaryAccounts), async account => {
      if (performance.now() >= deadline) { truncated = true; return; }
      for (const name of await this.names(this.accountPath(project, account), true, false)) categories.add(name);
    });
    const categoryNames = [...categories].sort((left, right) => Buffer.compare(Buffer.from(left), Buffer.from(right)));
    return { accountCount: accountList.length, categoryNames, categoryScanTruncated: truncated };
  }

  async search(project: string, options: StorageSearchOptions): Promise<StorageSearchResult> {
    return this.locks(project).read(() => this.scan(project, options));
  }

  private async scan(project: string, options: StorageSearchOptions): Promise<StorageSearchResult> {
    const limit = Math.max(1, Math.min(maxSearchLimit, options.limit));
    const queryLower = options.query?.trim().toLocaleLowerCase() ?? '';
    const accountLower = options.account?.trim().toLocaleLowerCase() ?? '';
    const categoryLower = options.category?.trim().toLocaleLowerCase() ?? '';
    const fieldLower = options.field?.trim().toLocaleLowerCase() ?? '';
    const valueType = options.valueType;
    const recursive = Boolean(queryLower || fieldLower || valueType);

    const matches: StorageSearchMatch[] = [];
    const deadline = performance.now() + maxSearchMs;
    let scannedAccounts = 0;
    let scannedFiles = 0;
    let skippedFiles = 0;
    let truncated = false;

    const inspect = (account: string, category: string, fields: Map<string, WireValue>): void => {
      const rootTable = recordValue(Object.fromEntries(fields));
      const visit = (entries: [WireValue, WireValue][], prefix: string[], depth: number): void => {
        for (const [key, value] of entries) {
          if (truncated) return;
          if (matches.length >= limit || performance.now() >= deadline) { truncated = true; return; }
          const keyToken = formatScalarToken(key);
          const path = [...prefix, keyToken];
          const keyText = fieldLower || queryLower ? searchableScalarText(key).toLocaleLowerCase() : '';
          const pathText = fieldLower ? path.join(' ').toLocaleLowerCase() : '';
          const scalarText = !queryLower || value[0] === 'table' ? '' : searchableScalarText(value).toLocaleLowerCase();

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
    };
    const accounts = (await this.names(this.projectPath(project), false))
      .filter(account => !accountLower || account.toLocaleLowerCase().includes(accountLower));
    for (let i = 0; i < accounts.length && !truncated; i += fileWorkers) {
      if (scannedFiles >= maxSearchFiles || matches.length >= limit || performance.now() >= deadline) { truncated = true; break; }
      const batch = accounts.slice(i, i + fileWorkers);
      const categories = await mapFiles(batch, account => this.names(this.accountPath(project, account), true));
      const files: { account: string; category: string }[] = [];
      for (const [index, names] of categories.entries()) {
        ++scannedAccounts;
        for (const category of names) {
          if (categoryLower && !category.toLocaleLowerCase().includes(categoryLower)) continue;
          files.push({ account: batch[index], category });
          if (files.length + scannedFiles > maxSearchFiles) break;
        }
        if (files.length + scannedFiles > maxSearchFiles) break;
      }
      for (let j = 0; j < files.length && !truncated; j += fileWorkers) {
        if (scannedFiles >= maxSearchFiles || matches.length >= limit || performance.now() >= deadline) { truncated = true; break; }
        const next = files.slice(j, j + Math.min(fileWorkers, maxSearchFiles - scannedFiles));
        const documents = await mapFiles(next, ({ account, category }) =>
          this.readDocument(this.filePath(project, account, category)).catch(() => undefined));
        scannedFiles += next.length;
        for (const [index, document] of documents.entries()) {
          if (matches.length >= limit || performance.now() >= deadline) { truncated = true; break; }
          if (document === undefined) ++skippedFiles;
          else if (document) inspect(next[index].account, next[index].category, document.fields);
        }
        if (scannedFiles === maxSearchFiles && j + next.length < files.length) truncated = true;
      }
    }
    return { matches, scannedAccounts, scannedFiles, skippedFiles, truncated };
  }
}
