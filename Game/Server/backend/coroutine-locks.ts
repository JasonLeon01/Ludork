import { invalid } from './wire.ts';

interface Waiter {
  keys: string[];
  grant: () => void;
}

export class CoroutineLocks {
  private readonly held = new Map<AbortSignal, string[]>();
  private readonly occupied = new Set<string>();
  private readonly waiting = new Set<Waiter>();

  acquire(owner: AbortSignal, keys: string[]): Promise<void> {
    owner.throwIfAborted();
    if (!keys.length || keys.length > 64 || this.held.has(owner)) invalid('Expected 1–64 lock keys and no nested locks.');
    return new Promise((resolve, reject) => {
      const ordered = Array.from(new Set(keys)).sort();
      const waiter = { keys: ordered, grant: () => {
        owner.removeEventListener('abort', cancel);
        this.held.set(owner, ordered);
        for (const key of ordered) this.occupied.add(key);
        resolve();
      } };
      const cancel = (): void => {
        this.waiting.delete(waiter);
        reject(owner.reason);
        this.drain();
      };
      owner.addEventListener('abort', cancel, { once: true });
      this.waiting.add(waiter);
      this.drain();
    });
  }

  release(owner: AbortSignal): void {
    const keys = this.held.get(owner);
    if (!keys) return;
    this.held.delete(owner);
    for (const key of keys) this.occupied.delete(key);
    this.drain();
  }

  private drain(): void {
    const reserved = new Set(this.occupied);
    for (const waiter of this.waiting) {
      if (!waiter.keys.some(key => reserved.has(key))) {
        this.waiting.delete(waiter);
        waiter.grant();
      }
      for (const key of waiter.keys) reserved.add(key);
    }
  }
}
