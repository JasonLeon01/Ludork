import { constants } from 'node:fs';
import { open, unlink } from 'node:fs/promises';
import type { FileHandle } from 'node:fs/promises';
import { join } from 'node:path';
import { setImmediate as yieldTurn } from 'node:timers/promises';
import { crc32 } from 'node:zlib';
import { tag } from './binary.ts';
import { ApiError } from './errors.ts';
import { StorageIndex } from './storage-index.ts';
import type { Location, RecordData } from './storage-index.ts';
import { disk, mapFiles, readExactly, syncDirectory, writeExactly } from './storage-io.ts';
import { createSegment, loadManifest, prepare, publish, scan, seal, uniqueName } from './storage-journal.ts';
import type { Manifest, Prepared, Segment } from './storage-journal.ts';
import type { StorageChange } from './storage.ts';

const maxGroupBytes = 4 * 1024 * 1024;
const rotateBytes = 64 * 1024 * 1024;

interface Pending {
  record: Prepared;
  signal: AbortSignal;
  result: PromiseWithResolvers<void>;
}

interface Shard extends Segment { buffers: Buffer[]; buffered: number }
interface Move { location: Location; destination: string; offset: number }

function storageFailure(): ApiError {
  return new ApiError(500, 'StorageFailure', 'Project storage is unavailable. An interrupted write may have committed.');
}

export class StorageProject {
  readonly index = new StorageIndex();
  private readonly directory: string;
  private readonly capacity: number;
  private readonly cache = new Map<Location, Buffer>();
  private readonly loading = new Map<Location, Promise<Buffer>>();
  private readonly invalidated = new WeakSet<Location>();
  private readonly handles = new Map<string, Promise<FileHandle>>();
  private readonly readers = new Set<Promise<unknown>>();
  private readonly queue: Pending[] = [];
  private readonly stats = { cacheBytes: 0, cacheHits: 0, cacheMisses: 0, diskReads: 0,
    commits: 0, syncs: 0, compactions: 0, queueBytes: 0, queueDepth: 0 };
  private manifest!: Manifest;
  private activeBytes = 0;
  private sequence = 0;
  private failed = false;
  private writer?: Promise<void>;
  private compaction?: Promise<void>;

  constructor(directory: string, cacheMiB: number) {
    this.directory = directory;
    this.capacity = cacheMiB * 1024 * 1024;
  }

  async recover(): Promise<void> {
    this.manifest = await loadManifest(this.directory);
    const { snapshot, checkpoint, sealed, active } = this.manifest;
    this.sequence = checkpoint;
    await mapFiles(snapshot, file => scan(this.directory, file.name, file.bytes, record => {
      if (record.sequence > checkpoint) throw storageFailure();
      this.index.apply(file.name, record);
    }));
    for (const file of [...sealed, { name: active, bytes: undefined }]) {
      this.activeBytes = await scan(this.directory, file.name, file.bytes, record => {
        if (record.sequence !== ++this.sequence) throw storageFailure();
        this.index.apply(file.name, record);
      });
    }
    if (sealed.length || this.activeBytes >= rotateBytes) await this.rotate();
  }

  summary() {
    const { names, nextCursor } = this.index.categories.page({ limit: 100 });
    return { ...this.stats, fieldCount: this.index.fieldCount, accountCount: this.index.accounts.size,
      categoryNames: names, categoryScanTruncated: nextCursor !== null,
      walBytes: this.activeBytes + this.manifest.sealed.reduce((total, file) => total + file.bytes, 0),
      compacting: !!this.compaction, writable: !this.failed };
  }

  // The query captures its index entries synchronously before its first await.
  // Its files stay readable through an overlapping snapshot publication.
  async read<T>(operation: () => Promise<T>): Promise<T> {
    const task = operation();
    this.readers.add(task);
    try { return await task; }
    finally { this.readers.delete(task); }
  }

  private file(name: string): Promise<FileHandle> {
    let handle = this.handles.get(name);
    if (!handle) {
      const flags = name === this.manifest.active ? constants.O_APPEND | constants.O_RDWR : constants.O_RDONLY;
      handle = open(join(this.directory, name), flags);
      this.handles.set(name, handle);
    }
    return handle;
  }

  private evict(location: Location): void {
    if (this.cache.delete(location)) this.stats.cacheBytes -= location.length;
  }

  private remember(location: Location, value: Buffer): void {
    if (location.length > this.capacity || this.invalidated.has(location)) return;
    while (this.stats.cacheBytes + location.length > this.capacity || this.cache.size >= 262144) {
      this.evict(this.cache.keys().next().value!);
    }
    this.cache.set(location, value);
    this.stats.cacheBytes += location.length;
  }

  // Only refresh hot entries. Bulk imports must not displace the active read
  // set, and a cached field must never keep its entire input frame alive.
  private replace = (previous: Location, next: Location, value: Buffer): void => {
    if (this.loading.has(previous)) this.invalidated.add(previous);
    else if (!this.cache.has(previous)) return;
    this.evict(previous);
    if (value[0] !== tag.nil && value.length <= this.capacity) {
      const copy = Buffer.allocUnsafeSlow(value.length);
      value.copy(copy);
      this.remember(next, copy);
    }
  };

  async load(location: Location): Promise<Buffer> {
    const cached = this.cache.get(location);
    if (cached) {
      ++this.stats.cacheHits;
      this.cache.delete(location);
      this.cache.set(location, cached);
      return cached;
    }
    ++this.stats.cacheMisses;
    const pending = this.loading.get(location);
    if (pending) return pending;
    const request = disk(async () => {
      ++this.stats.diskReads;
      const { file, offset, length, crc } = location;
      const value = await readExactly(await this.file(file), offset, length);
      if (crc32(value) !== crc) throw storageFailure();
      this.remember(location, value);
      return value;
    });
    this.loading.set(location, request);
    try { return await request; }
    catch { this.failed = true; throw storageFailure(); }
    finally { this.loading.delete(location); }
  }

  write(changes: StorageChange[], signal: AbortSignal): Promise<void> {
    if (this.failed) throw storageFailure();
    signal.throwIfAborted();
    const record = prepare(changes);
    if (this.stats.queueDepth >= 4096 || this.stats.queueBytes + record.bytes.length > 32 * 1024 * 1024) {
      throw new ApiError(429, 'RateLimited', 'Storage queue full.', 1);
    }
    ++this.stats.queueDepth;
    this.stats.queueBytes += record.bytes.length;
    const result = Promise.withResolvers<void>();
    this.queue.push({ record, signal, result });
    if (!this.writer) this.writer = this.drain();
    return result.promise;
  }

  private settle(job: Pending, error?: Error): void {
    --this.stats.queueDepth;
    this.stats.queueBytes -= job.record.bytes.length;
    if (error) job.result.reject(error);
    else job.result.resolve();
  }

  // The first submit starts the write. Requests received during I/O form
  // the next group, with no timer or artificial collection interval.
  private async drain(): Promise<void> {
    while (this.queue.length) {
      const group: Pending[] = [];
      let bytes = 0;
      while (this.queue.length && group.length < 256 && bytes + this.queue[0].record.bytes.length <= maxGroupBytes) {
        const job = this.queue.shift()!;
        if (job.signal.aborted) this.settle(job, job.signal.reason);
        else { group.push(job); bytes += job.record.bytes.length; }
      }
      if (!group.length) continue;
      try {
        if (this.failed) throw storageFailure();
        await this.commit(group, bytes);
        for (const job of group) this.settle(job);
        group.length = 0;
        if (this.activeBytes >= rotateBytes && !this.compaction) await this.rotate();
      } catch {
        this.failed = true;
        for (const job of [...group, ...this.queue.splice(0)]) this.settle(job, storageFailure());
      }
    }
    this.writer = undefined;
  }

  private async commit(group: Pending[], bytes: number): Promise<void> {
    const name = this.manifest.active;
    let end = this.activeBytes;
    const records = group.map(({ record }, i) => {
      const data = seal(record, this.sequence + i + 1, Date.now(), end);
      end += record.bytes.length;
      return data;
    });
    const body = group.length === 1 ? group[0].record.bytes : Buffer.concat(group.map(job => job.record.bytes), bytes);
    await disk(async () => {
      const file = await this.file(name);
      await writeExactly(file, body);
      await file.sync();
    });
    ++this.stats.syncs;
    this.stats.commits += records.length;
    this.activeBytes = end;
    this.sequence += records.length;
    // No awaits in this publication step. A single read cannot observe a partial batch.
    for (const record of records) this.index.apply(name, record, this.replace);
  }

  private async rotate(): Promise<void> {
    const next = await createSegment(this.directory, uniqueName() + '.wal');
    const sealed = [...this.manifest.sealed, { name: this.manifest.active, bytes: this.activeBytes }];
    const manifest = { ...this.manifest, sealed, active: next.name };
    await publish(this.directory, manifest);
    this.manifest = manifest;
    this.activeBytes = next.bytes;
    this.index.freeze(this.sequence);
    this.compaction = this.compact([...manifest.snapshot, ...sealed], this.sequence)
      .catch(() => { this.failed = true; })
      .finally(() => { this.index.thaw(); this.compaction = undefined; });
  }

  private async compact(inputs: Segment[], checkpoint: number): Promise<void> {
    const generation = uniqueName();
    const shards: Shard[] = Array.from({ length: 16 }, (_, i) =>
      ({ name: generation + '-' + i.toString(16) + '.ldata', buffers: [], bytes: 40, buffered: 0 }));
    const moves: Move[] = [];
    const flush = async (last = false): Promise<void> => {
      const pending = shards.filter(shard => shard.buffered && (last || shard.buffered >= 128 * 1024));
      await mapFiles(pending, async shard => {
        if (shard.bytes === 40) await createSegment(this.directory, shard.name);
        await disk(async () => {
          const file = await open(join(this.directory, shard.name), constants.O_APPEND | constants.O_WRONLY);
          try {
            await writeExactly(file, Buffer.concat(shard.buffers, shard.buffered));
          } finally { await file.close(); }
        });
        shard.bytes += shard.buffered;
        shard.buffered = 0;
        shard.buffers = [];
      });
    };
    for (const source of inputs) {
      await scan(this.directory, source.name, source.bytes, record => {
        const buckets = new Map<Shard, { location: Location; item: RecordData['fields'][number] }[]>();
        for (const item of record.fields) {
          const location = this.index.atCheckpoint(source.name, item);
          if (!location) continue;
          const shard = shards[crc32(item.account + '\0' + item.category + '\0' + item.field) % shards.length];
          const entries = buckets.get(shard) ?? [];
          entries.push({ location, item });
          buckets.set(shard, entries);
        }
        for (const [shard, entries] of buckets) {
          const encoded = prepare(entries.map(entry => entry.item));
          const data = seal(encoded, record.sequence, record.time, shard.bytes + shard.buffered);
          for (const [i, field] of data.fields.entries()) {
            moves.push({ location: entries[i].location, destination: shard.name, offset: field.position });
          }
          shard.buffers.push(encoded.bytes);
          shard.buffered += encoded.bytes.length;
        }
      }, flush);
    }
    await flush(true);
    const snapshot = shards.filter(shard => shard.bytes > 40).map(({ name, bytes }) => ({ name, bytes }));
    await mapFiles(snapshot, ({ name }) => disk(async () => {
      const file = await open(join(this.directory, name), 'r+');
      try { await file.sync(); }
      finally { await file.close(); }
    }));
    const manifest = { checkpoint, snapshot, sealed: [], active: this.manifest.active };
    await publish(this.directory, manifest);
    this.manifest = manifest;
    for (const [i, move] of moves.entries()) {
      move.location.file = move.destination;
      move.location.offset = move.offset;
      if (i % 16384 === 0) await yieldTurn();
    }
    await Promise.allSettled(this.readers);
    await mapFiles(inputs, ({ name }) => disk(async () => {
      const file = this.handles.get(name);
      this.handles.delete(name);
      if (file) await (await file).close();
      await unlink(join(this.directory, name));
    }));
    await disk(() => syncDirectory(this.directory));
    ++this.stats.compactions;
  }

  async close(): Promise<void> {
    await this.writer;
    await this.compaction;
    await Promise.allSettled(this.readers);
    await mapFiles([...this.handles.values()], file => disk(async () => (await file).close()));
  }
}
