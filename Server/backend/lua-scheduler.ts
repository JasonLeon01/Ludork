import { ApiError } from './errors.ts';
import { unavailable } from './lua-runtime.ts';
import type { LuaRuntime } from './lua-runtime.ts';
import type { RuntimeLimits } from './config.ts';
import type { Invocation, LuaReply } from './net-protocol.ts';

interface ScheduledReply extends LuaReply { runtime: LuaRuntime }

interface Job {
  invocation: Invocation;
  bytes: number;
  deadline: number;
  timer: NodeJS.Timeout;
  controller: AbortController;
  resolve: (reply: ScheduledReply) => void;
  reject: (error: Error) => void;
  runtime?: LuaRuntime;
  running: boolean;
  lane: Set<Job>;
  key: string;
  done: boolean;
}

export class LuaScheduler {
  private readonly lanes = new Map<string, Set<Job>>();
  private readonly jobs = new Set<Job>();
  private readonly ready = new Map<LuaRuntime, Set<Job>>();
  private readonly bytes = new Map<LuaRuntime, number>();
  private readonly limits: RuntimeLimits;
  private readonly route: (invocation: Invocation) => LuaRuntime;
  pendingBytes = 0;
  rejected = 0;
  timeouts = 0;
  get pending(): number { return this.jobs.size; }

  constructor(limits: RuntimeLimits, route: (invocation: Invocation) => LuaRuntime) {
    this.limits = limits; this.route = route;
  }

  enqueue(invocation: Invocation, bytes: number, runtime?: LuaRuntime, key = invocation.sessionId): Promise<ScheduledReply> {
    const maintenance = ['disconnect', 'lost', 'start'].includes(invocation.request.type);
    if (this.pending >= this.limits.maxRequests + (maintenance ? 1024 : 0) ||
        this.pendingBytes + bytes > this.limits.maxRequestBytes + (maintenance ? 1048576 : 0)) {
      ++this.rejected;
      throw new ApiError(429, 'RateLimited', 'The project request queue is full.', 1);
    }
    return new Promise<ScheduledReply>((resolve, reject) => {
      const lane = (key && this.lanes.get(key)) || new Set<Job>();
      if (key) this.lanes.set(key, lane);
      const job: Job = {
        invocation, bytes, runtime, key, resolve, reject, lane, running: false, done: false,
        controller: new AbortController(), deadline: Date.now() + 10000, timer: setTimeout(() => this.expire(job), 10000)
      };
      lane.add(job);
      this.jobs.add(job);
      this.pendingBytes += bytes;
      if (lane.size === 1) { this.activate(job); this.wake(); }
    });
  }

  private expire(job: Job): void {
    this.cancel(job, new ApiError(504, 'Timeout', 'The operation timed out. Its writes may already have completed.'));
  }

  private cancel(job: Job, error: Error): void {
    if (job.done) return;
    job.controller.abort(error);
    this.settle(job, error);
    if (!job.running) { this.release(job); this.wake(); }
  }

  cancelWhere(matches: (invocation: Invocation, runtime?: LuaRuntime) => boolean, error: Error, key?: string): void {
    // Cancel from the tail so removing the head cannot reroute old work after a binding change.
    const jobs = key === undefined ? this.jobs : this.lanes.get(key);
    if (!jobs) return;
    for (const job of Array.from(jobs).reverse()) if (matches(job.invocation, job.runtime)) this.cancel(job, error);
    this.wake();
  }

  private settle(job: Job, error?: Error, reply?: LuaReply): void {
    if (job.done) return;
    job.done = true;
    clearTimeout(job.timer);
    if (error instanceof ApiError && error.code === 'Timeout') ++this.timeouts;
    if (error) job.reject(error); else job.resolve({ ...reply!, runtime: job.runtime! });
  }

  private activate(job: Job): void {
    try {
      const vm = job.runtime ?? this.route(job.invocation);
      job.runtime = vm;
      const queue = this.ready.get(vm) ?? new Set<Job>();
      queue.add(job);
      this.ready.set(vm, queue);
    } catch (error) { this.cancel(job, error instanceof Error ? error : unavailable()); }
  }

  private release(job: Job): void {
    this.jobs.delete(job);
    this.pendingBytes -= job.bytes;
    if (job.runtime) this.ready.get(job.runtime)?.delete(job);
    const first = job.lane.values().next().value === job;
    job.lane.delete(job);
    if (job.lane.size === 0) this.lanes.delete(job.key);
    else if (first) this.activate(job.lane.values().next().value!);
  }

  private async execute(job: Job, vm: LuaRuntime): Promise<void> {
    try {
      const reply = await vm.invoke(job.invocation, job.deadline, job.controller);
      if (Date.now() >= job.deadline) this.expire(job);
      else this.settle(job, undefined, reply);
    } catch (error) { this.settle(job, error instanceof Error ? error : unavailable()); }
    finally {
      const remaining = this.bytes.get(vm)! - job.bytes;
      if (remaining) this.bytes.set(vm, remaining); else this.bytes.delete(vm);
      this.release(job);
      // The caller must commit channel mutations and responses before the next turn.
      this.wake();
    }
  }

  private scheduled = false;
  wake(): void {
    if (this.scheduled || !this.ready.size) return;
    this.scheduled = true;
    queueMicrotask(() => { this.scheduled = false; this.dispatch(); });
  }

  private dispatch(): void {
    for (const [vm, queue] of this.ready) {
      const memory = (vm.id ? this.limits.childMemoryMiB : this.limits.mainMemoryMiB) * 1024 * 1024;
      for (const job of queue) {
        if (vm.stopped) { this.cancel(job, unavailable()); continue; }
        if (!vm.writable || vm.active >= this.limits.maxInFlight || vm.waiting >= this.limits.maxInFlight) break;
        if (Date.now() >= job.deadline) { this.expire(job); continue; }
        const used = this.bytes.get(vm) ?? 0;
        if (used > 0 && used + job.bytes > memory / 16) continue;
        queue.delete(job);
        this.bytes.set(vm, used + job.bytes);
        job.running = true;
        void this.execute(job, vm);
      }
      if (!queue.size) this.ready.delete(vm);
    }
  }
}
