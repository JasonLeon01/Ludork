import { ApiError } from './errors.ts';

interface Bucket { updated: number; tokens: number }

export class AccessLimits {
  private readonly buckets = new Map<string, Bucket>();
  private readonly capacity: number;
  private readonly refillMs: number;
  private cleanupAt = 0;

  constructor(capacity: number, refillMs: number) {
    this.capacity = capacity;
    this.refillMs = refillMs;
  }

  admit(key: string): void {
    const now = performance.now();
    if (now >= this.cleanupAt) {
      for (const [id, bucket] of this.buckets) {
        if (now - bucket.updated >= this.capacity * this.refillMs) this.buckets.delete(id);
      }
      this.cleanupAt = now + 30000;
    }
    const bucket = this.buckets.get(key);
    const available = bucket ? Math.min(this.capacity, bucket.tokens + (now - bucket.updated) / this.refillMs) : this.capacity;
    if (available < 1 || (!bucket && this.buckets.size >= 65536)) {
      throw new ApiError(429, 'RateLimited', 'Too many authentication attempts.', Math.max(1, Math.ceil((1 - available) * this.refillMs / 1000)));
    }
    this.buckets.set(key, { updated: now, tokens: available - 1 });
  }
}
