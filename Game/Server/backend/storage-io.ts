import { open } from 'node:fs/promises';
import type { FileHandle } from 'node:fs/promises';
import { availableParallelism } from 'node:os';

export const fileWorkers = availableParallelism();
const waiting = new Set<() => void>();
let active = 0;

export async function disk<T>(operation: () => Promise<T>): Promise<T> {
  if (active < fileWorkers) ++active;
  else await new Promise<void>(resolve => waiting.add(resolve));
  try { return await operation(); }
  finally {
    const next = waiting.values().next().value;
    if (next) { waiting.delete(next); next(); }
    else --active;
  }
}

export async function mapFiles<T, R>(items: readonly T[], operation: (item: T, index: number) => Promise<R>): Promise<R[]> {
  const results = new Array<R>(items.length);
  let index = 0;
  async function run(): Promise<void> {
    while (index < items.length) {
      const next = index++;
      try { results[next] = await operation(items[next], next); }
      catch (error) { index = items.length; throw error; }
    }
  }
  // In particular, do not remove a failed transaction's staging directory while another writer is still using it.
  const workers = await Promise.allSettled(Array.from({ length: Math.min(fileWorkers, items.length) }, run));
  for (const worker of workers) if (worker.status === 'rejected') throw worker.reason;
  return results;
}

export async function syncDirectory(path: string): Promise<void> {
  // Windows cannot open directories for fsync through Node. All files are flushed before publication.
  if (process.platform === 'win32') return;
  const handle = await open(path, 'r');
  try { await handle.sync(); }
  finally { await handle.close(); }
}

export async function readExactly(file: FileHandle, offset: number, size: number): Promise<Buffer> {
  const result = Buffer.allocUnsafeSlow(size);
  let count = 0;
  while (count < size) {
    const { bytesRead } = await file.read(result, count, size - count, offset + count);
    if (!bytesRead) throw new Error('Unexpected end of storage file.');
    count += bytesRead;
  }
  return result;
}

export async function writeExactly(file: FileHandle, bytes: Buffer): Promise<void> {
  let offset = 0;
  while (offset < bytes.length) {
    const { bytesWritten } = await file.write(bytes, offset, bytes.length - offset);
    if (!bytesWritten) throw new Error('Short storage write.');
    offset += bytesWritten;
  }
}
