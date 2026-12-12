import { ApiError } from './errors.ts';

export class StorageLocks {
  private readonly pending = new Map<string, Promise<void>>();
  private readers = new Set<Promise<void>>();
  private published = Promise.resolve();
  private unavailable = false;

  private check(): void {
    if (this.unavailable) throw new ApiError(500, 'StorageFailure', 'A committed storage transaction requires recovery before this project can access data.');
  }

  failClosed(): void { this.unavailable = true; }

  async write(paths: string[], operation: () => Promise<void>): Promise<void> {
    // Reserve the entire ordered set synchronously, before waiting for any of its previous owners.
    const release = Promise.withResolvers<void>();
    const previous = new Set<Promise<void>>();
    for (const path of paths.sort()) {
      const owner = this.pending.get(path);
      if (owner) previous.add(owner);
      this.pending.set(path, release.promise);
    }
    try {
      await Promise.all(previous);
      this.check();
      await operation();
    } finally {
      for (const path of paths) if (this.pending.get(path) === release.promise) this.pending.delete(path);
      release.resolve();
    }
  }

  async read<T>(operation: () => Promise<T>): Promise<T> {
    const readers = this.readers;
    const release = Promise.withResolvers<void>();
    readers.add(release.promise);
    try {
      await this.published;
      this.check();
      return await operation();
    } finally {
      readers.delete(release.promise);
      release.resolve();
    }
  }

  async publish(operation: () => Promise<void>): Promise<void> {
    // Later readers wait behind this commit, including when an earlier management query is still scanning.
    const previous = Promise.all([this.published, ...this.readers]);
    this.readers = new Set();
    const release = Promise.withResolvers<void>();
    this.published = release.promise;
    try {
      await previous;
      this.check();
      await operation();
    } finally { release.resolve(); }
  }
}
