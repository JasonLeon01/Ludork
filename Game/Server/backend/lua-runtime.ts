import { fork } from 'node:child_process';
import type { ChildProcess, ForkOptions } from 'node:child_process';
import { ApiError } from './errors.ts';
import { CoroutineLocks } from './coroutine-locks.ts';
import type { RuntimeLimits } from './config.ts';
import type { Failure, Invocation, LuaReply, OnlineSession } from './net-protocol.ts';

interface ModuleInfo { interval: number; allowAnonymous: boolean }

type Host = (invocation: Invocation, name: string, args: Buffer, signal: AbortSignal) => Promise<Buffer>;
type Reply = { type: 'result'; id: number } & (({ ok: true } & LuaReply) | ({ ok: false; reset?: boolean } & Failure));
type HostCall = { type: 'host_call'; id: number; hostId: number; name: string; args: Buffer };
type Message = Reply | HostCall | { type: 'ready'; modules: Record<string, ModuleInfo> } | { type: 'stats'; memory: number }
  | { type: 'pause' } | { type: 'drain' } | ({ type: 'fatal' } & Failure);
interface Call {
  invocation: Invocation;
  controller: AbortController;
  waiting?: Promise<void>;
  resolve: (reply: LuaReply) => void;
  reject: (error: Error) => void;
}

export function unavailable(message = 'The Lua runtime is unavailable.'): ApiError {
  return new ApiError(503, 'ServerFailure', message);
}

export class LuaRuntime {
  readonly id: string;
  readonly locks = new CoroutineLocks();
  readonly modules = new Map<string, ModuleInfo>();
  private readonly calls = new Map<number, Call>();
  private readonly operations = new Set<Promise<void>>();
  private readonly host: Host;
  private readonly onFailure: (error: Error) => void;
  private readonly onDrain: () => void;
  private child?: ChildProcess;
  private heartbeat?: NodeJS.Timeout;
  private startup?: (error: Error) => void;
  private lastMessage = performance.now();
  private sequence = 0;
  private pendingSends = 0;
  private blocked = false;
  private outputBlocked = false;
  memory = 0;
  ready = false;
  stopped = false;

  constructor(id: string, host: Host, onFailure: (error: Error) => void, onDrain: () => void) {
    this.id = id; this.host = host; this.onFailure = onFailure; this.onDrain = onDrain;
  }

  get active(): number { return this.calls.size; }
  get waiting(): number { return this.operations.size; }
  get writable(): boolean { return this.ready && !this.blocked && !this.outputBlocked; }

  async start(project: string, directory: string, entry: string, sessions: OnlineSession[], limits: RuntimeLimits): Promise<void> {
    const options: ForkOptions & { windowsHide: boolean } = {
      execArgv: [], windowsHide: true, stdio: ['ignore', 'inherit', 'inherit', 'ipc'], serialization: 'advanced'
    };
    const child = fork(new URL('./lua-worker.js', import.meta.url), [], options);
    this.child = child;
    this.lastMessage = performance.now();
    await new Promise<void>((resolve, reject) => {
      this.startup = reject;
      this.heartbeat = setInterval(() => {
        if (performance.now() - this.lastMessage > (this.ready ? 3500 : 10000)) this.fail(unavailable('The Lua process stopped responding.'));
      }, 500);
      child.on('error', () => this.fail(unavailable('The Lua process failed.')));
      child.once('exit', () => this.fail(unavailable('The Lua process exited.')));
      child.once('disconnect', () => this.fail(unavailable('Lua IPC closed.')));
      child.on('message', (msg: Message) => {
        if (this.stopped) return;
        if (this.ready || msg.type === 'ready') this.lastMessage = performance.now();
        if (msg.type === 'ready') {
          for (const [name, info] of Object.entries(msg.modules)) this.modules.set(name, info);
          this.ready = true;
          this.startup = undefined;
          resolve();
        } else if (msg.type === 'fatal') this.fail(unavailable(msg.message));
        else if (msg.type === 'stats') this.memory = msg.memory;
        else if (msg.type === 'pause') this.outputBlocked = true;
        else if (msg.type === 'drain') { this.outputBlocked = false; this.onDrain(); }
        else if (msg.type === 'result' && !msg.ok && msg.reset) this.fail(unavailable('The Lua VM exhausted its memory.'));
        else this.receive(msg);
      });
      this.send({ type: 'init', directory, entry, project, vmId: this.id, sessions, limits });
    });
  }

  bindAccount(sessionId: string, accountId: string): void {
    this.send({ type: 'account', sessionId, accountId });
  }

  private send(message: object): void {
    if (this.stopped) return;
    ++this.pendingSends;
    try {
      if (!this.child!.send(message, error => {
        --this.pendingSends;
        if (error) this.fail(unavailable('Lua IPC write failed.'));
        else if (this.blocked && this.pendingSends === 0) { this.blocked = false; this.onDrain(); }
      })) this.blocked = true;
    } catch { this.fail(unavailable('Lua IPC write failed.')); }
  }

  private receive(msg: Reply | HostCall): void {
    const call = this.calls.get(msg.id);
    if (!call) return;
    if (msg.type === 'result') {
      this.calls.delete(msg.id);
      if (msg.ok) call.resolve({ data: msg.data, events: msg.events });
      else call.reject(new ApiError(500, msg.code, msg.message, msg.retryAfterSeconds));
    } else if (msg.type === 'host_call' && !call.waiting) {
      const respond = (reply: object): void => {
        if (this.calls.get(msg.id) === call) this.send({ type: 'host_result', id: msg.id, hostId: msg.hostId, ...reply });
      };
      const operation = this.host(call.invocation, msg.name, msg.args, call.controller.signal)
        .then(data => respond({ ok: true, data }), (error: unknown) => {
          const failure = error instanceof ApiError ? error : unavailable('The Lua host operation failed.');
          respond({ ok: false, code: failure.code, message: failure.message, retryAfterSeconds: failure.retryAfterSeconds });
        }).finally(() => {
          this.operations.delete(operation);
          call.waiting = undefined;
          this.onDrain();
        });
      call.waiting = operation;
      this.operations.add(operation);
    }
  }

  async invoke(invocation: Invocation, deadline: number, controller: AbortController): Promise<LuaReply> {
    const id = ++this.sequence;
    const { signal } = controller;
    signal.throwIfAborted();
    if (!this.ready) throw unavailable();
    let call: Call;
    const cancel = (): void => {
      if (!this.calls.delete(id)) return;
      this.send({ type: 'cancel', id });
      call.reject(signal.reason);
    };
    try {
      return await new Promise<LuaReply>((resolve, reject) => {
        call = { invocation, controller, resolve, reject };
        this.calls.set(id, call);
        signal.addEventListener('abort', cancel, { once: true });
        this.send({ type: 'invoke', id, invocation, deadline });
      });
    } finally {
      signal.removeEventListener('abort', cancel);
      await call!.waiting;
      this.locks.release(signal);
    }
  }

  private fail(error: Error): void {
    if (this.stopped) return;
    const running = this.ready;
    void this.close(error);
    if (running) this.onFailure(error);
  }

  private closing?: Promise<void>;
  close(error: Error = unavailable()): Promise<void> {
    if (this.closing) return this.closing;
    this.stopped = true;
    this.ready = false;
    clearInterval(this.heartbeat);
    this.startup?.(error);
    this.startup = undefined;
    for (const call of this.calls.values()) call.controller.abort(error);
    const child = this.child;
    this.closing = Promise.allSettled([...this.operations, new Promise<void>(resolve => {
      if (!child || child.exitCode !== null || child.signalCode !== null) { resolve(); return; }
      child.once('exit', () => resolve());
      child.kill();
      setTimeout(() => { if (child.exitCode === null && child.signalCode === null) child.kill('SIGKILL'); }, 1000).unref();
    })]).then(() => undefined);
    return this.closing;
  }
}
