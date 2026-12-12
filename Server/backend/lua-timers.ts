import { ApiError } from './errors.ts';
import type { InternalRequest } from './net-protocol.ts';

export class LuaTimers {
  private readonly timers = new Map<string, NodeJS.Timeout>();
  private readonly invoke: (request: InternalRequest) => Promise<void>;
  private readonly available: () => boolean;
  private lastError = -Infinity;
  private closed = false;
  delayMs = 0;

  constructor(available: () => boolean, invoke: (request: InternalRequest) => Promise<void>) {
    this.available = available;
    this.invoke = invoke;
  }

  schedule(module: string, interval: number, repeat: boolean, timerId?: number): void {
    if (this.closed) throw new ApiError(503, 'ServerFailure', 'Timer service is stopping.');
    const key = timerId === undefined ? 'tick:' + module : String(timerId);
    if (this.timers.size >= 4096 || this.timers.has(key)) throw new ApiError(429, 'RateLimited', 'Timer limit reached.', 1);
    let last = performance.now();
    let due = last + interval;
    const fire = async (): Promise<void> => {
      const now = performance.now();
      const elapsed = (now - last) / 1000;
      if (timerId === undefined) this.delayMs = Math.round(Math.max(0, now - due));
      // Leave the callback registered while the VM is saturated. Only one wakeup
      // is pending, and elapsed time includes all missed periods.
      if (!this.available()) {
        this.timers.set(key, setTimeout(fire, Math.min(50, Math.max(10, interval))));
        return;
      }
      last = now;
      if (!repeat) this.timers.delete(key);
      try {
        await this.invoke(timerId === undefined
          ? { type: 'tick', module, deltaSeconds: elapsed } : { type: 'timer', module, timerId });
      } catch (error) {
        if (!this.closed && now - this.lastError >= 1000) {
          this.lastError = now;
          console.error('Lua timer failed:', module, error instanceof ApiError ? error.code : 'ServerFailure');
        }
      }
      if (repeat && this.timers.has(key)) {
        due += Math.max(1, Math.floor((performance.now() - due) / interval) + 1) * interval;
        this.timers.set(key, setTimeout(fire, Math.max(1, due - performance.now())));
      }
    };
    this.timers.set(key, setTimeout(fire, interval));
  }

  cancel(id: number): void {
    clearTimeout(this.timers.get(String(id)));
    this.timers.delete(String(id));
  }

  close(): void {
    this.closed = true;
    for (const timer of this.timers.values()) clearTimeout(timer);
    this.timers.clear();
  }
}
