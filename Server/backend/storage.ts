import { Worker } from 'node:worker_threads';
import { ApiError } from './errors.ts';
import type { StorageProject } from './storage-project.ts';
import type { WireValue } from './wire.ts';

export { maxBatchFields } from './storage-journal.ts';

export interface StorageChange { account: string; category: string; field: string; value: Buffer }
export interface PageOptions { after?: string; query?: string; limit?: number; descending?: boolean; field?: string }
export interface NamesPage { names: string[]; nextCursor: string | null }
export interface CategoryDocument {
  value: WireValue;
  sizeBytes: number;
  updatedAt: string;
  nextCursor: string | null;
  fieldCount: number;
}
export type ProjectStorageSummary = ReturnType<StorageProject['summary']>;
export interface StorageSearchOptions {
  query?: string;
  account?: string;
  category?: string;
  field?: string;
  valueType?: WireValue[0];
  limit: number;
}

export interface StorageSearchMatch {
  field: string;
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

export type StorageRequest =
  | { op: 'recover'; projects: string[] }
  | { op: 'close' }
  | { op: 'summary'; project: string }
  | { op: 'accountExists'; project: string; account: string }
  | { op: 'listAccounts'; project: string; category?: string; sampleCount: bigint }
  | { op: 'pageAccounts'; project: string; options: PageOptions & { category?: string } }
  | { op: 'categories'; project: string; account: string; options: PageOptions }
  | { op: 'readCategory'; project: string; account: string; category: string; options: PageOptions }
  | { op: 'readField'; project: string; account: string; category: string; field: string }
  | { op: 'listFields'; project: string; account: string; category: string; before?: string; limit: number }
  | { op: 'write'; project: string; changes: StorageChange[] }
  | { op: 'search'; project: string; options: StorageSearchOptions };

interface Pending { resolve: (value: unknown) => void; reject: (error: Error) => void }
type Reply = { id: number; data: unknown; error?: { status: number; code: string; message: string; retryAfterSeconds?: number } };

function asBuffer(value: Uint8Array): Buffer { return Buffer.from(value.buffer, value.byteOffset, value.byteLength); }

// One storage worker shares a disk concurrency budget across all projects.
// Each project owns its writer queue, commit sequence, index and cache.
export class Storage {
  private readonly worker: Worker;
  private readonly pending = new Map<number, Pending>();
  private readonly queuedBytes = new Map<string, number>();
  private next = 0;
  private closed = false;
  private failed = false;

  constructor(root: string, cacheMiB: Record<string, number> = {}) {
    this.worker = new Worker(new URL('./storage-worker.js', import.meta.url), { workerData: { root, cacheMiB }, execArgv: [] });
    this.worker.on('message', ({ id, data, error }: Reply) => {
      const pending = this.pending.get(id);
      if (error) pending?.reject(new ApiError(error.status, error.code, error.message, error.retryAfterSeconds));
      else pending?.resolve(data);
    });
    const fail = (): void => {
      this.failed = true;
      for (const call of this.pending.values()) call.reject(new ApiError(500, 'StorageFailure', 'The storage worker stopped.'));
    };
    this.worker.on('error', fail);
    this.worker.on('exit', fail);
  }

  private async request<T>(request: StorageRequest, signal?: AbortSignal): Promise<T> {
    signal?.throwIfAborted();
    if (this.failed || (this.closed && request.op !== 'close')) throw new ApiError(500, 'StorageFailure', 'The storage worker is unavailable.');
    const project = 'project' in request ? request.project : '';
    const bytes = request.op === 'write' ? request.changes.reduce((n, change) => n + change.value.length + 199, 0) : 128;
    const total = (this.queuedBytes.get(project) ?? 0) + bytes;
    if (request.op !== 'close' && (this.pending.size >= 8192 || total > 32 * 1024 * 1024)) {
      throw new ApiError(429, 'RateLimited', 'The storage worker queue is full.', 1);
    }
    const id = ++this.next;
    const pending = Promise.withResolvers<unknown>();
    const cancel = (): void => this.worker.postMessage({ id, cancel: true });
    this.pending.set(id, pending);
    this.queuedBytes.set(project, total);
    signal?.addEventListener('abort', cancel, { once: true });
    try {
      this.worker.postMessage({ id, request });
      const result = await pending.promise;
      signal?.throwIfAborted();
      return result as T;
    } finally {
      this.pending.delete(id);
      this.queuedBytes.set(project, this.queuedBytes.get(project)! - bytes);
      signal?.removeEventListener('abort', cancel);
    }
  }

  async recover(projects: string[]): Promise<void> {
    try { await this.request({ op: 'recover', projects }); }
    catch (error) { await this.worker.terminate(); throw error; }
  }

  async close(): Promise<void> {
    if (this.closed) return;
    this.closed = true;
    try { if (!this.failed) await this.request({ op: 'close' }); }
    finally { await this.worker.terminate(); }
  }

  accountExists(project: string, account: string, signal?: AbortSignal): Promise<boolean> {
    return this.request({ op: 'accountExists', project, account }, signal);
  }

  listAccounts(project: string, category: string | undefined, sampleCount: bigint, signal?: AbortSignal): Promise<string[]> {
    return this.request({ op: 'listAccounts', project, category, sampleCount }, signal);
  }

  pageAccounts(project: string, { signal, ...options }: PageOptions & { category?: string; signal?: AbortSignal } = {}): Promise<NamesPage> {
    return this.request({ op: 'pageAccounts', project, options }, signal);
  }

  categories(project: string, account: string, options: PageOptions = {}): Promise<NamesPage> {
    return this.request({ op: 'categories', project, account, options });
  }

  readCategory(project: string, account: string, category: string, options: PageOptions = {}): Promise<CategoryDocument | null> {
    return this.request({ op: 'readCategory', project, account, category, options });
  }

  async readField(project: string, account: string, category: string, field: string, signal?: AbortSignal): Promise<{ found: boolean; value: Buffer }> {
    const value = await this.request<Uint8Array | null>({ op: 'readField', project, account, category, field }, signal);
    return { found: value !== null, value: value === null ? Buffer.from([0]) : asBuffer(value) };
  }

  async listFields(project: string, account: string, category: string, before: string | undefined, limit: number, signal?: AbortSignal): Promise<{ entries: { key: string; value: Buffer }[]; nextCursor: string | null }> {
    const page = await this.request<{ entries: { key: string; value: Uint8Array }[]; nextCursor: string | null }>(
      { op: 'listFields', project, account, category, before, limit }, signal);
    return { entries: page.entries.map(item => ({ key: item.key, value: asBuffer(item.value) })), nextCursor: page.nextCursor };
  }

  writeField(project: string, account: string, category: string, field: string, value: Buffer, signal?: AbortSignal): Promise<void> {
    return this.writeBatch(project, [{ account, category, field, value }], signal);
  }

  writeBatch(project: string, changes: StorageChange[], signal?: AbortSignal): Promise<void> {
    return this.request({ op: 'write', project, changes }, signal);
  }

  summarizeProject(project: string): Promise<ProjectStorageSummary> { return this.request({ op: 'summary', project }); }

  search(project: string, options: StorageSearchOptions): Promise<StorageSearchResult> {
    return this.request({ op: 'search', project, options });
  }
}
