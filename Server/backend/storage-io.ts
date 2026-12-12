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
