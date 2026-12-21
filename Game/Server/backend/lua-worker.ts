import { readFile, readdir } from 'node:fs/promises';
import { availableParallelism } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { decorateFunction, LUA_REGISTRYINDEX, LuaEventMasks, LuaFactory, LuaRawResult, LuaReturn, LuaType } from 'wasmoon';
import type { LuaEngine, LuaThread } from 'wasmoon';
import type { RuntimeLimits } from './config.ts';
import { isSharedLuaDirectory } from './lua-files.ts';
import { Writer } from './binary.ts';
import { ApiError } from './errors.ts';
import { encodeArgs, encodeSnapshot, handlerError, installBridge, pushPayload, readText } from './lua-bridge.ts';
import { maxNameBytes } from './net-protocol.generated.ts';
import { errorMessage, replyPayloadLimit } from './net-protocol.ts';
import type { Failure, Invocation, NetEvent, OnlineSession } from './net-protocol.ts';
import { networkName } from './wire.ts';

interface Init {
  type: 'init';
  directory: string;
  entry: string;
  project: string;
  vmId: string;
  sessions: OnlineSession[];
  limits: RuntimeLimits;
}

interface ModuleInfo { interval: number; allowAnonymous: boolean }

type HostResult = { type: 'host_result'; id: number; hostId: number } & ({ ok: true; data: Buffer } | ({ ok: false } & Failure));
type Task = HostResult | { type: 'invoke'; id: number; invocation: Invocation; deadline: number };
type Command = Init | Task | { type: 'account'; sessionId: string; accountId: string } | { type: 'cancel'; id: number } | { type: 'shutdown' };

interface Job {
  id: number;
  thread: LuaThread;
  reference: number;
  kind: Invocation['request']['type'];
  outputLimit: number;
  input?: HostResult | Invocation;
  deadline: number;
  remaining: number;
  hostId: number;
  events: NetEvent[];
  eventBytes: number;
}

const bootstrap = `package.path = "/app/?.lua;/project/?.lua"
package.cpath = ""
package.loadlib = nil
io = nil
os = nil
debug = nil
dofile = nil
loadfile = nil
load = nil
package.loaded.io = nil
package.loaded.os = nil
package.loaded.debug = nil
local Net = require("Framework.Net")
__Dispatch = Net.Dispatch
__Setup = Net.Setup
__BindSessionAccount = Net.BindSessionAccount`;

async function mount(factory: LuaFactory, directory: string): Promise<void> {
  const files: { source: string; target: string }[] = [];
  async function collect(source: string, target: string): Promise<void> {
    for (const entry of await readdir(source, { withFileTypes: true })) {
      if (target === '/app' && !isSharedLuaDirectory(entry.name)) continue;
      const path = join(source, entry.name);
      const destination = `${target}/${entry.name}`;
      if (entry.isDirectory() && entry.name !== 'stub') await collect(path, destination);
      else if (entry.isFile() && entry.name.endsWith('.lua') && !entry.name.endsWith('.d.lua')) files.push({ source: path, target: destination });
    }
  }
  const lua = fileURLToPath(new URL('../lua', import.meta.url));
  if (directory !== lua) await collect(lua, '/app');
  await collect(directory, '/project');
  const pending = files.values();
  await Promise.all(Array.from({ length: Math.min(files.length, availableParallelism()) }, async () => {
    for (const file of pending) await factory.mountFile(file.target, await readFile(file.source));
  }));
}

function failure(error: unknown): Failure {
  return {
    code: error instanceof ApiError ? error.code : 'ServerFailure',
    message: error instanceof Error ? errorMessage(error.message) : 'The Lua handler failed.',
    retryAfterSeconds: error instanceof ApiError ? error.retryAfterSeconds : undefined
  };
}

function timeout(): never {
  throw new ApiError(504, 'Timeout', 'The Lua execution time limit was exceeded. Writes may already have completed.');
}

class LuaWorker {
  private readonly engine: LuaEngine;
  private readonly project: string;
  private readonly vmId: string;
  private readonly limits: RuntimeLimits;
  private readonly jobs = new Map<number, Job>();
  private readonly threads = new Map<number, Job>();
  private readonly deferred = new Map<number, Task>();
  private pendingWrites = 0;
  private paused = false;
  private readonly hook: number;
  private readonly decoder: number;
  private readonly modules: Record<string, ModuleInfo> = Object.create(null);
  private readonly maxBuffered: number;
  private buffered = 0;
  private nextHostId = 0;
  private sliceEnd = 0;

  constructor(engine: LuaEngine, init: Init) {
    this.engine = engine;
    this.project = init.project;
    this.vmId = init.vmId;
    this.limits = init.limits;
    const memory = (init.vmId ? init.limits.childMemoryMiB : init.limits.mainMemoryMiB) * 1024 * 1024;
    this.maxBuffered = Math.max(init.limits.maxEventBytes, memory / 2);
    const global = engine.global;
    global.setMemoryMax(memory);
    installBridge(global, (address, event) => this.enqueue(address, event));
    global.pushValue(decorateFunction((thread: LuaThread) => {
      const id = Number(thread.lua.lua_tointegerx(thread.address, 1, null));
      this.pushInput(thread, this.jobs.get(id)!.input!);
      return new LuaRawResult(1);
    }, { receiveThread: true, receiveArgsQuantity: true }));
    this.decoder = global.lua.luaL_ref(global.address, LUA_REGISTRYINDEX);

    // Lua inherits hooks on nested coroutines. Keep the callback alive for the
    // VM and set the clock only around synchronous execution on this thread.
    const lua = global.lua;
    this.hook = lua.module.addFunction((address: number) => {
      if (performance.now() < this.sliceEnd) return;
      if (lua.lua_isyieldable(address)) lua.lua_yieldk(address, 0, 0, null);
      else {
        lua.lua_pushstring(address, 'The Lua execution time limit was exceeded.');
        lua.lua_error(address);
      }
    }, 'vii');
  }

  start(entry: string, sessions: OnlineSession[]): Record<string, ModuleInfo> {
    const global = this.engine.global;
    const thread = global.newThread();
    const { lua, address } = thread;
    this.sliceEnd = performance.now() + 9000;
    lua.lua_sethook(address, this.hook, LuaEventMasks.Count, 1000);
    try {
      thread.loadString(bootstrap);
      thread.runSync();
      thread.loadFile(`/project/${entry}`);
      thread.runSync();
      thread.setTop(0);
      lua.lua_getglobal(address, '__Setup');
      thread.pushValue(sessions);
      const result = thread.resume(1);
      thread.assertOk(result.result);
      if (result.result !== LuaReturn.Ok || performance.now() >= this.sliceEnd) timeout();
      if (lua.lua_type(address, -1) !== LuaType.Table) throw new Error('Lua setup must return a module list.');
      lua.lua_pushnil(address);
      while (lua.lua_next(address, -2)) {
        const name = networkName(readText(thread, -2, maxNameBytes), 'Module');
        if (lua.lua_type(address, -1) !== LuaType.Table) throw new Error('Invalid module settings.');
        thread.pushValue('interval');
        if (lua.lua_rawget(address, -2) !== LuaType.Number) throw new Error('Missing tick interval.');
        const interval: number = thread.getValue(-1);
        if (!Number.isSafeInteger(interval) || interval < 0 || interval > 2147483647) throw new Error('Invalid tick interval.');
        thread.pop();
        thread.pushValue('allowAnonymous');
        if (lua.lua_rawget(address, -2) !== LuaType.Boolean) throw new Error('Invalid module admission policy.');
        this.modules[name] = { interval, allowAnonymous: Boolean(lua.lua_toboolean(address, -1)) };
        thread.pop(2);
      }
      return this.modules;
    } finally {
      thread.close();
      global.pop();
    }
  }

  private enqueue(address: number, event: NetEvent): void {
    const job = this.threads.get(address);
    if (!job || job.kind === 'snapshot') throw new Error('This handler cannot send notifications.');
    const bytes = event.targets.reduce((total, target) => total + Buffer.byteLength(target), event.frame?.length ?? 0);
    if (job.events.length >= this.limits.maxEvents || job.eventBytes + bytes > this.limits.maxEventBytes ||
        this.buffered + bytes > this.maxBuffered) throw new Error('The event queue is full.');
    job.eventBytes += bytes;
    this.buffered += bytes;
    job.events.push(event);
  }

  // A false return means Node has already queued this message. Stop producing
  // results until the write callbacks drain, including for work already in IPC.
  private send(message: object): void {
    ++this.pendingWrites;
    const writable = process.send!(message, undefined, undefined, error => {
      if (error) process.exit(1);
      if (--this.pendingWrites || !this.paused) return;
      for (const task of this.deferred.values()) {
        this.deferred.delete(task.id);
        this.run(task);
        if (this.pendingWrites) return;
      }
      this.paused = false;
      process.send?.({ type: 'drain' });
    });
    if (!writable && !this.paused) {
      this.paused = true;
      process.send?.({ type: 'pause' });
    }
  }

  handle(message: Task): void {
    if (this.paused) this.deferred.set(message.id, message);
    else this.run(message);
  }

  private run(message: Task): void {
    if (message.type === 'invoke') this.invoke(message.id, message.invocation, message.deadline);
    else {
      const job = this.jobs.get(message.id);
      if (job && job.hostId === message.hostId) this.resume(job, message);
    }
  }

  private invoke(id: number, invocation: Invocation, deadline: number): void {
    const global = this.engine.global;
    const { request } = invocation;
    if ((request.type === 'rpc' || request.type === 'send' || request.type === 'snapshot') &&
        !invocation.accountId && !this.modules[request.module]?.allowAnonymous) {
      this.send({ type: 'result', id, ok: false, code: 'AuthenticationRequired', message: 'A bound account is required.' });
      return;
    }
    const thread = global.newThread();
    // Global stack indices shift when earlier jobs finish. A registry reference
    // pins exactly this coroutine until completion or cancellation.
    const reference = global.lua.luaL_ref(global.address, LUA_REGISTRYINDEX);
    const job: Job = {
      id, thread, reference, kind: request.type,
      outputLimit: replyPayloadLimit(request),
      deadline: performance.now() + (deadline - Date.now()), remaining: 500, hostId: 0, events: [], eventBytes: 0
    };
    this.jobs.set(id, job);
    this.threads.set(thread.address, job);
    thread.lua.lua_sethook(thread.address, this.hook, LuaEventMasks.Count, 1000);
    thread.lua.lua_getglobal(thread.address, '__Dispatch');
    this.resume(job, invocation);
  }

  account(sessionId: string, accountId: string): void {
    const global = this.engine.global;
    const { lua, address } = global;
    lua.lua_getglobal(address, '__BindSessionAccount');
    global.pushValue(sessionId);
    global.pushValue(accountId);
    global.assertOk(lua.lua_pcallk(address, 2, 0, 0, 0, null));
  }

  private pushInput(thread: LuaThread, input: Invocation | HostResult): void {
    if ('request' in input) {
      const { request } = input;
      const session = {
        sessionId: input.sessionId, projectName: this.project, vmId: this.vmId, accountId: input.accountId,
        peerAddress: input.peer ?? '', clientAddress: input.clientAddress ?? input.peer ?? ''
      };
      if (request.type === 'rpc' || request.type === 'send') {
        const { args, ...header } = request;
        thread.pushValue({ ...header, ...session });
        pushPayload(thread, 'args', args);
      } else if (request.type === 'snapshot') {
        const { params, ...header } = request;
        thread.pushValue({ ...header, ...session });
        pushPayload(thread, 'params', params);
      } else if ('data' in request) {
        const { data, ...header } = request;
        thread.pushValue({ ...header, ...session });
        pushPayload(thread, 'data', data);
      } else thread.pushValue({ ...request, ...session });
    } else if (input.ok) {
      const { data, ...header } = input;
      thread.pushValue(header);
      pushPayload(thread, 'data', data);
    } else thread.pushValue(input);
  }

  private prepare(job: Job, input: Invocation | HostResult): void {
    const global = this.engine.global;
    const { lua, address } = global;
    // Decode inside a protected Lua call, including on a coroutine's second
    // resume. A large message exhausting the allocator must not panic the VM.
    const top = global.getTop();
    job.input = input;
    try {
      lua.lua_rawgeti(address, LUA_REGISTRYINDEX, BigInt(this.decoder));
      lua.lua_pushinteger(address, BigInt(job.id));
      const status = lua.lua_pcallk(address, 1, 1, 0, 0, null);
      if (status === LuaReturn.ErrorRun) throw handlerError(global);
      if (status === LuaReturn.ErrorMem) throw new RangeError('The Lua VM exhausted its memory.');
      global.assertOk(status);
      lua.lua_xmove(address, job.thread.address, 1);
    } finally {
      global.setTop(top);
      job.input = undefined;
    }
  }

  private resume(job: Job, argument: Invocation | HostResult): void {
    const { id, thread } = job;
    const start = performance.now();
    this.sliceEnd = Math.min(job.deadline, start + job.remaining);
    try {
      if (start >= this.sliceEnd) timeout();
      if (!thread.lua.lua_checkstack(thread.address, 1)) throw new Error('Insufficient Lua stack space.');
      this.prepare(job, argument);
      if (performance.now() >= this.sliceEnd) timeout();
      const result = thread.resume(1);
      if (result.result === LuaReturn.ErrorMem) throw new Error('The Lua VM exhausted its memory.');
      if (performance.now() >= this.sliceEnd) timeout();
      if (result.result === LuaReturn.ErrorRun) throw handlerError(thread);
      thread.assertOk(result.result);
      if (result.result === LuaReturn.Yield) {
        if (!result.resultCount) throw new Error('Invalid Lua host request.');
        const name = readText(thread, -result.resultCount, 128);
        const args = encodeArgs(thread, result.resultCount - 1);
        thread.pop(result.resultCount);
        const now = performance.now();
        if (now >= this.sliceEnd) timeout();
        job.remaining -= now - start;
        job.hostId = ++this.nextHostId;
        this.send({ type: 'host_call', id, hostId: job.hostId, name, args });
        return;
      }
      let data: Buffer | undefined;
      if (job.kind === 'snapshot') {
        if (result.resultCount !== 1) throw new Error('Snapshot must return one table.');
        data = encodeSnapshot(thread, new Writer(job.outputLimit));
      } else if (job.kind === 'rpc') data = encodeArgs(thread, result.resultCount, new Writer(job.outputLimit));
      if (performance.now() >= this.sliceEnd) timeout();
      this.send({ type: 'result', id, ok: true, data, events: job.events });
    } catch (error) {
      const reset = thread.lua.lua_status(thread.address) === LuaReturn.ErrorMem;
      this.send({ type: 'result', id, ok: false, reset, ...failure(error) });
    }
    this.cancel(id);
  }

  cancel(id: number): void {
    this.deferred.delete(id);
    const job = this.jobs.get(id);
    if (!job) return;
    const { thread } = job;
    this.jobs.delete(id);
    this.threads.delete(thread.address);
    this.buffered -= job.eventBytes;
    this.sliceEnd = performance.now();
    thread.lua.lua_resetthread(thread.address);
    thread.close();
    thread.lua.luaL_unref(thread.address, LUA_REGISTRYINDEX, job.reference);
  }

  close(): void {
    this.engine.global.close();
    this.engine.global.lua.module.removeFunction(this.hook);
  }
}

let worker: LuaWorker | undefined;

async function initialise(init: Init): Promise<void> {
  const factory = new LuaFactory();
  await mount(factory, init.directory);
  const engine = await factory.createEngine({ enableProxy: false, injectObjects: false, traceAllocations: true });
  worker = new LuaWorker(engine, init);
  const modules = worker.start(init.entry, init.sessions);
  process.send?.({ type: 'ready', modules });
  setInterval(() => process.send?.({ type: 'stats', memory: engine.global.getMemoryUsed() }), 1000).unref();
}

process.on('message', (message: Command) => {
  if (message.type === 'init') void initialise(message).catch(error => {
    process.send?.({ type: 'fatal', ...failure(error) });
    process.exitCode = 1;
    process.disconnect?.();
  });
  else if (message.type === 'invoke' || message.type === 'host_result') worker!.handle(message);
  else if (message.type === 'account') worker?.account(message.sessionId, message.accountId);
  else if (message.type === 'cancel') worker?.cancel(message.id);
  else if (message.type === 'shutdown') { worker?.close(); process.exit(0); }
});
process.on('disconnect', () => process.exit(0));
