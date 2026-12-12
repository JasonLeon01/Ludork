import { ApiError } from './errors.ts';
import { luaEntry, runtimeLimits } from './config.ts';
import type { ProjectConfig, RuntimeLimits } from './config.ts';
import { Channels } from './channels.ts';
import { LuaRuntime, unavailable } from './lua-runtime.ts';
import { LuaScheduler } from './lua-scheduler.ts';
import { LuaTimers } from './lua-timers.ts';
import type { LuaServices } from './lua-services.ts';
import type { InternalRequest, Invocation, NetRequest } from './net-protocol.ts';
import { countValue, nil, readArguments, strings, textValue } from './host-values.ts';
import { tag } from './binary.ts';
import { invalid, networkName } from './wire.ts';
import { identifier } from './identity.ts';

interface VM {
  runtime: LuaRuntime;
  channels: Channels;
  timers: LuaTimers;
  modules: Set<string>;
  started: boolean;
}

interface Connection {
  peer: string;
  clientAddress: string;
  accountId?: string;
  send: (frame: Buffer, child: boolean) => void;
  reset: (scope: 'project' | 'child', modules: string[]) => void;
  child?: VM;
  binding?: VM;
  ready: boolean;
}

export type LuaProjectStatus = ReturnType<LuaProject['status']>;

export class LuaProject {
  private readonly project: string;
  private readonly config: ProjectConfig;
  private readonly directory: string;
  private readonly services: LuaServices;
  private readonly limits: RuntimeLimits;
  private readonly scheduler: LuaScheduler;
  private readonly connections = new Map<string, Connection>();
  private readonly children = new Map<string, VM>();
  private main: VM;
  private state: 'ready' | 'starting' | 'unavailable' = 'unavailable';
  private stopping = false;
  private restarts = 0;
  private boundCount = 0;
  private failedMessages = 0;
  private lastMessageError = -Infinity;
  private recovering?: Promise<void>;

  constructor(project: string, config: ProjectConfig, directory: string, services: LuaServices) {
    this.project = project; this.config = config; this.directory = directory; this.services = services;
    this.limits = runtimeLimits(config.runtime);
    this.main = this.create('');
    this.scheduler = new LuaScheduler(this.limits, invocation => this.route(invocation).runtime);
  }

  private create(id: string): VM {
    const runtime = new LuaRuntime(id,
      (invocation, name, args, signal) => this.host(vm, invocation, name, args, signal),
      error => this.failed(vm, error), () => this.scheduler.wake());
    const vm: VM = {
      runtime, modules: new Set(), started: false,
      channels: new Channels((sessionId, frame) => {
        if (this.state === 'ready') this.connections.get(sessionId)?.send(frame, !!id);
      }),
      timers: new LuaTimers(
        () => vm.started && runtime.writable && this.scheduler.pending < this.limits.maxRequests &&
          this.scheduler.pendingBytes + 128 <= this.limits.maxRequestBytes,
        request => this.internal(vm, request)
      )
    };
    return vm;
  }

  async start(): Promise<void> {
    this.state = 'starting';
    const vm = this.main;
    const sessions = Array.from(this.connections, ([sessionId, session]) => ({ sessionId, peerAddress: session.peer, clientAddress: session.clientAddress, accountId: session.accountId }));
    try {
      await vm.runtime.start(this.project, this.directory, luaEntry(this.config.luaEntry), sessions, this.limits);
      const gone = [];
      for (const { sessionId, peerAddress } of sessions) {
        if (this.connections.has(sessionId)) vm.channels.add(sessionId);
        else gone.push(this.internal(vm, { type: 'disconnect', module: '', reason: 'closed' }, sessionId, peerAddress));
      }
      await Promise.allSettled(gone);
      await this.initialise(vm, nil);
      this.state = 'ready';
      for (const connection of this.connections.values()) if (connection.ready) connection.reset('project', []);
    } catch (error) {
      this.state = 'unavailable';
      await this.stopAll();
      throw error;
    }
  }

  private async initialise(vm: VM, data: Buffer): Promise<void> {
    await this.internal(vm, { type: 'start', module: '', source: '', data });
    if (vm.runtime.stopped || this.stopping) throw unavailable();
    vm.started = true;
    for (const [module, { interval }] of vm.runtime.modules) if (interval) vm.timers.schedule(module, interval, true);
  }

  private route(invocation: Invocation): VM {
    const { sessionId, request } = invocation;
    const session = this.connections.get(sessionId);
    if (!session?.ready || this.state !== 'ready' || this.stopping) throw unavailable();
    const child = session.child;
    if (session.binding?.modules.has(request.module)) throw unavailable('Session binding in progress.');
    const vm = child?.modules.has(request.module) ? child : this.main;
    const registration = vm.runtime.modules.get(request.module);
    if (!registration) invalid('The network module is not registered.');
    if (!session.accountId && !registration.allowAnonymous) {
      throw new ApiError(403, 'AuthenticationRequired', 'This module requires a bound account.');
    }
    invocation.accountId = session.accountId;
    invocation.clientAddress = session.clientAddress;
    return vm;
  }

  async connect(id: string, session: Connection, acknowledge: () => void): Promise<void> {
    if (this.stopping || this.state !== 'ready') throw unavailable();
    this.connections.set(id, session);
    const vm = this.main;
    try {
      const reply = await this.scheduler.enqueue({ request: { type: 'connect', module: '' }, sessionId: id, peer: session.peer, clientAddress: session.clientAddress }, 128, vm.runtime);
      if (vm !== this.main || !this.connections.has(id) || vm.runtime.stopped) throw unavailable();
      vm.channels.add(id);
      vm.channels.commit(reply.events, acknowledge);
      session.ready = true;
    } catch (error) {
      await this.disconnect(id, 'failed');
      throw error;
    }
  }

  async disconnect(id: string, reason: string): Promise<void> {
    const session = this.connections.get(id);
    if (!session) return;
    this.connections.delete(id);
    if (session.accountId) --this.boundCount;
    this.scheduler.cancelWhere(() => true, unavailable('The connection was closed.'), id);
    const vms = [this.main, session.child ?? (session.binding?.channels.has(id) ? session.binding : undefined)];
    await Promise.all(vms.map(async vm => {
      if (!vm) return;
      vm.channels.remove(id);
      if (vm.runtime.ready) {
        await this.internal(vm, { type: 'disconnect', module: '', reason }, id, session.peer, id, session)
          .catch(() => { if (!vm.runtime.stopped) console.error('Lua disconnect callback failed for', this.project); });
      }
    }));
  }

  async request(id: string, request: NetRequest, bytes: number, acknowledge?: (data: Buffer) => void): Promise<void> {
    const session = this.connections.get(id);
    if (!session?.ready || this.state !== 'ready') throw unavailable();
    const invocation = { request, sessionId: id, peer: session.peer };
    const result = await this.scheduler.enqueue(invocation, bytes);
    const vm = result.runtime === this.main.runtime ? this.main : session.child;
    if (!vm || vm.runtime !== result.runtime || vm.runtime.stopped || !this.connections.has(id)) throw unavailable('Session routing changed.');
    vm.channels.commit(result.events, acknowledge ? () => acknowledge(result.data!) : undefined);
  }

  messageFailed(error: unknown): void {
    ++this.failedMessages;
    const now = performance.now();
    if (now - this.lastMessageError >= 1000) {
      this.lastMessageError = now;
      console.error('One-way dispatch failed for', this.project, error instanceof ApiError ? error.code : 'ServerFailure');
    }
  }

  private async internal(vm: VM, request: InternalRequest, sessionId = '', peer?: string, key = '', session = this.connections.get(sessionId)): Promise<void> {
    const bytes = 'data' in request ? request.data.length + 128 : 128;
    const reply = await this.scheduler.enqueue({ request, sessionId, peer, clientAddress: session?.clientAddress, accountId: session?.accountId }, bytes, vm.runtime, key);
    if (vm.runtime.stopped) throw unavailable();
    vm.channels.commit(reply.events);
  }

  private async host(vm: VM, invocation: Invocation, name: string, data: Buffer, signal: AbortSignal): Promise<Buffer> {
    signal.throwIfAborted();
    const writable = vm === this.main && invocation.request.type !== 'snapshot';
    if (name === 'WriteField' || name === 'WriteBatch') {
      if (!writable) invalid('Only writable main VM handlers may persist data.');
      if (name === 'WriteBatch') return this.services.batch(this.project, data, signal);
    }
    const args = readArguments(data);
    const arg = (index: number): Buffer => args[index - 1] ?? nil;
    const text = (index: number): string => textValue(arg(index), 'Argument');
    const runtime = vm.runtime;
    if (name === 'Acquire') {
      await runtime.locks.acquire(signal, strings(arg(1), 64).map(key => identifier(key, 'Lock key', 128)));
      return nil;
    }
    if (name === 'Release') { runtime.locks.release(signal); return nil; }
    if (['ReadField', 'ListFields', 'AccountExists', 'ListAccounts', 'ListAccountsPage', 'WriteField'].includes(name)) {
      return this.services.call(this.project, invocation, name, args, signal);
    }
    if (name.startsWith('Crypto.')) {
      return this.services.crypto.execute(this.project, invocation.clientAddress, name.slice(7), args);
    }
    if (name === 'BindAccount') {
      const { sessionId } = invocation;
      const session = this.connections.get(sessionId);
      if (!writable || invocation.request.type !== 'rpc' || !session?.ready) invalid('Only a main VM RPC can bind its own connection.');
      const account = identifier(text(1), 'Account');
      if (session.accountId && session.accountId !== account) invalid('The connection is already bound.');
      if (!session.accountId) {
        session.accountId = account;
        invocation.accountId = account;
        ++this.boundCount;
        runtime.bindAccount(sessionId, account);
        (session.child ?? session.binding)?.runtime.bindAccount(sessionId, account);
      }
      return nil;
    }
    if (invocation.request.type === 'snapshot') invalid('Snapshots cannot change runtime state.');
    if (name === 'Schedule' || name === 'CancelTimer') {
      const id = Number(countValue(arg(1), 0n, BigInt(Number.MAX_SAFE_INTEGER), 'Timer'));
      if (name === 'CancelTimer') vm.timers.cancel(id);
      else {
        const interval = Number(countValue(arg(2), 0n, 2147483647n, 'Interval'));
        const repeat = arg(3);
        if (!id || !interval || (repeat[0] !== tag.no && repeat[0] !== tag.yes) || !runtime.modules.has(text(4))) invalid('Invalid timer.');
        vm.timers.schedule(text(4), interval, repeat[0] === tag.yes, id);
      }
      return nil;
    }
    const id = text(1);
    if (name === 'Post') {
      if (vm !== this.main && id !== '') invalid('Child VMs may only message the main VM.');
      const target = id === '' ? this.main : this.children.get(id);
      const module = networkName(text(2), 'Module');
      if (!target?.started || target === vm || !target.runtime.modules.has(module)) invalid('Invalid message destination.');
      const request: InternalRequest = { type: 'message', module, source: runtime.id, data: arg(3) };
      const bytes = request.data.length + 128;
      const pending = this.scheduler.enqueue({ request, sessionId: '', peer: undefined }, bytes, target.runtime, 'messages:' + id);
      void pending.then(reply => {
        if (!target.runtime.stopped) target.channels.commit(reply.events);
      }).catch(() => { if (!target.runtime.stopped) console.error('Lua VM message failed for', this.project); });
      return nil;
    }
    if (vm !== this.main || this.stopping) invalid('Only the main VM can control child VMs.');
    if (name === 'CreateVM') {
      identifier(id, 'VM');
      if (this.children.has(id)) invalid('VM already exists.');
      if (this.children.size >= this.limits.maxChildren) throw new ApiError(429, 'RateLimited', 'Child VM capacity reached.', 1);
      let entry: string;
      try { entry = luaEntry(text(2)); }
      catch { return invalid('A project-relative child Lua entry is required.'); }
      const child = this.create(id);
      for (const module of strings(arg(3), 128)) child.modules.add(networkName(module, 'Module'));
      this.children.set(id, child);
      const abort = (): void => { void this.destroy(child, false); };
      signal.addEventListener('abort', abort, { once: true });
      try {
        await child.runtime.start(this.project, this.directory, entry, [], this.limits);
        for (const module of child.modules) if (!child.runtime.modules.has(module)) invalid('Child entry did not register ' + module);
        await this.initialise(child, arg(4));
        return nil;
      } catch (error) { await this.destroy(child, false); throw error; }
      finally { signal.removeEventListener('abort', abort); }
    }
    const child = this.children.get(id);
    if (!child?.started) invalid('Unknown child VM.');
    if (name === 'DestroyVM') { await this.destroy(child, false); return nil; }
    const sessionId = text(2);
    const session = this.connections.get(sessionId);
    if (!session?.ready) invalid('Expected an online session.');
    if (name === 'BindSession') {
      if (session.child || session.binding) invalid('Session is already bound.');
      session.binding = child;
      child.channels.add(sessionId);
      try {
        await this.internal(child, { type: 'connect', module: '' }, sessionId, session.peer);
        signal.throwIfAborted();
        if (session.binding !== child || !this.connections.has(sessionId)) throw unavailable();
        session.child = child;
      } catch (error) {
        child.channels.remove(sessionId);
        if (this.connections.has(sessionId) && !child.runtime.stopped) {
          await this.internal(child, { type: 'disconnect', module: '', reason: 'failed' }, sessionId, session.peer).catch(() => undefined);
        }
        throw error;
      } finally { session.binding = undefined; }
    } else if (name === 'UnbindSession') {
      if (session.child !== child) invalid('Session is not bound to this VM.');
      this.detach(child, sessionId, session);
      session.binding = child;
      try { await this.internal(child, { type: 'disconnect', module: '', reason: 'unbound' }, sessionId, session.peer); }
      finally { session.binding = undefined; }
    } else invalid('Unknown host operation.');
    return nil;
  }

  private detach(child: VM, id: string, session: Connection): void {
    child.channels.remove(id);
    session.child = undefined;
    session.binding = undefined;
    this.scheduler.cancelWhere((i, vm) => vm === child.runtime || (!vm && child.modules.has(i.request.module)), unavailable('Child binding ended.'), id);
  }

  private async destroy(vm: VM, crashed: boolean): Promise<void> {
    if (this.children.get(vm.runtime.id) !== vm) return vm.runtime.close();
    this.children.delete(vm.runtime.id);
    vm.timers.close();
    for (const id of vm.channels.ids()) {
      const session = this.connections.get(id);
      if (!session) continue;
      this.detach(vm, id, session);
      if (crashed) session.reset('child', Array.from(vm.modules));
    }
    vm.channels.clear();
    this.scheduler.cancelWhere((invocation, runtime) => runtime === vm.runtime ||
      (invocation.request.type === 'message' && invocation.request.source === vm.runtime.id), unavailable());
    await vm.runtime.close();
    if (crashed && this.state === 'ready') await this.internal(this.main, { type: 'lost', module: '', source: vm.runtime.id });
  }

  private failed(vm: VM, error: Error): void {
    if (this.stopping) return;
    console.error('Lua VM stopped:', this.project, vm.runtime.id || 'main', error.message);
    if (vm !== this.main) {
      void this.destroy(vm, true).catch(() => console.error('Lua VM loss callback failed for', this.project));
    } else if (this.state === 'ready') {
      this.state = 'starting';
      ++this.restarts;
      this.recovering = this.stopAll().then(async () => {
        if (this.stopping) return;
        this.main = this.create('');
        await this.start();
      }).catch(() => { this.state = 'unavailable'; console.error('Lua recovery failed for', this.project); });
    }
  }

  private async stopAll(): Promise<void> {
    this.main.timers.close();
    this.main.channels.clear();
    this.scheduler.cancelWhere(() => true, unavailable('Project runtime restarted.'));
    await Promise.all([this.main.runtime.close(), ...Array.from(this.children.values(), vm => this.destroy(vm, false))]);
  }

  status() {
    const vms = [this.main, ...this.children.values()];
    const sum = (value: (vm: VM) => number): number => vms.reduce((total, vm) => total + value(vm), 0);
    const active = sum(vm => vm.runtime.active);
    return {
      state: this.state, entry: luaEntry(this.config.luaEntry), restarts: this.restarts,
      activeInvocations: active, hostCalls: sum(vm => vm.runtime.waiting),
      queuedInvocations: this.scheduler.pending - active, queuedBytes: this.scheduler.pendingBytes,
      maxRequests: this.limits.maxRequests, maxRequestBytes: this.limits.maxRequestBytes,
      memoryBytes: sum(vm => vm.runtime.memory), children: this.children.size,
      tickDelayMs: Math.max(...vms.map(vm => vm.timers.delayMs)), channels: sum(vm => vm.channels.size),
      rejected: this.scheduler.rejected, timeouts: this.scheduler.timeouts
    };
  }

  get authenticated(): number { return this.boundCount; }
  get sendFailures(): number { return this.failedMessages; }
  get online(): number { return this.connections.size; }

  async close(): Promise<void> {
    this.stopping = true;
    this.main.timers.close();
    for (const vm of this.children.values()) vm.timers.close();
    await Promise.all(Array.from(this.connections.keys(), id => this.disconnect(id, 'shutdown')));
    await this.stopAll();
    await this.recovering;
  }
}
