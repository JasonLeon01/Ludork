import { readFile, readdir } from 'node:fs/promises';
import { availableParallelism } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LUA_REGISTRYINDEX, LuaEventMasks, LuaFactory, LuaReturn, LuaType } from 'wasmoon';
import type { LuaEngine, LuaThread } from 'wasmoon';
import type { RuntimeLimits } from './config.ts';
import { ApiError } from './errors.ts';
import { handlerError, installBridge, readText } from './lua-bridge.ts';
import type { Failure, Invocation, NetEvent, OnlineSession } from './net-protocol.ts';
import { maxDepth, networkName, validateWire } from './wire.ts';
import type { WireValue } from './wire.ts';

interface Init {
  type: 'init';
  directory: string;
  entry: string;
  project: string;
  vmId: string;
  sessions: OnlineSession[];
  limits: RuntimeLimits;
}

type HostResult = { type: 'host_result'; id: number; hostId: number } & ({ ok: true; data: WireValue } | ({ ok: false } & Failure));
type Task = HostResult | { type: 'invoke'; id: number; invocation: Invocation; deadline: number };
type Command = Init | Task | { type: 'cancel'; id: number } | { type: 'shutdown' };

interface Job {
  id: number;
  thread: LuaThread;
  reference: number;
  snapshot: boolean;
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
__EncodeBytes = nil
__DecodeBytes = nil`;

async function mount(factory: LuaFactory, directory: string): Promise<void> {
  const files: { source: string; target: string }[] = [];
  async function collect(source: string, target: string): Promise<void> {
    for (const entry of await readdir(source, { withFileTypes: true })) {
      if (target === '/app' && entry.name === 'templates') continue;
      const path = join(source, entry.name);
      const destination = `${target}/${entry.name}`;
      if (entry.isDirectory() && entry.name !== 'stub') await collect(path, destination);
      else if (entry.isFile() && entry.name.endsWith('.lua') && !entry.name.endsWith('.d.lua')) files.push({ source: path, target: destination });
    }
  }
  await collect(fileURLToPath(new URL('../lua/', import.meta.url)), '/app');
  await collect(directory, '/project');
  const pending = files.values();
  await Promise.all(Array.from({ length: Math.min(files.length, availableParallelism()) }, async () => {
    for (const file of pending) await factory.mountFile(file.target, await readFile(file.source));
  }));
}

function failure(error: unknown): Failure {
  return {
    code: error instanceof ApiError ? error.code : 'ServerFailure',
    message: error instanceof Error ? error.message.slice(0, 4096) : 'The Lua handler failed.',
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

  start(entry: string, sessions: OnlineSession[]): Record<string, number> {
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
      const modules: Record<string, number> = Object.create(null);
      lua.lua_pushnil(address);
      while (lua.lua_next(address, -2)) {
        const name = networkName(readText(thread, -2, 128), 'Module');
        const interval = thread.getValue(-1);
        if (!Number.isSafeInteger(interval) || interval < 0) throw new Error('Invalid tick interval.');
        modules[name] = interval;
        thread.pop();
      }
      return modules;
    } finally {
      thread.close();
      global.pop();
    }
  }

  private enqueue(address: number, event: NetEvent): void {
    const job = this.threads.get(address);
    if (!job || job.snapshot) throw new Error('This handler cannot send notifications.');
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
    const thread = global.newThread();
    // Global stack indices shift when earlier jobs finish. A registry reference
    // pins exactly this coroutine until completion or cancellation.
    const reference = global.lua.luaL_ref(global.address, LUA_REGISTRYINDEX);
    const job: Job = {
      id, thread, reference, snapshot: invocation.request.type === 'snapshot',
      deadline: performance.now() + (deadline - Date.now()), remaining: 500, hostId: 0, events: [], eventBytes: 0
    };
    this.jobs.set(id, job);
    this.threads.set(thread.address, job);
    thread.lua.lua_sethook(thread.address, this.hook, LuaEventMasks.Count, 1000);
    thread.lua.lua_getglobal(thread.address, '__Dispatch');
    this.resume(job, {
      ...invocation.request, sessionId: invocation.sessionId, projectName: this.project,
      peerAddress: invocation.peer ?? '', vmId: this.vmId
    });
  }

  private resume(job: Job, argument: object): void {
    const { id, thread } = job;
    const start = performance.now();
    this.sliceEnd = Math.min(job.deadline, start + job.remaining);
    try {
      if (start >= this.sliceEnd) timeout();
      // A tagged table nests a value, an entries array and a pair per Lua level.
      if (!thread.lua.lua_checkstack(thread.address, maxDepth * 6 + 32)) throw new Error('Insufficient Lua stack space.');
      thread.pushValue(argument);
      const result = thread.resume(1);
      if (result.result === LuaReturn.ErrorMem) throw new Error('The Lua VM exhausted its memory.');
      if (performance.now() >= this.sliceEnd) timeout();
      if (result.result === LuaReturn.ErrorRun) throw handlerError(thread);
      thread.assertOk(result.result);
      if (result.result === LuaReturn.Yield) {
        if (result.resultCount !== 2) throw new Error('Invalid Lua host request.');
        const name = readText(thread, -2, 128);
        const args = validateWire(JSON.parse(readText(thread, -1)));
        thread.pop(2);
        const now = performance.now();
        if (now >= this.sliceEnd) timeout();
        job.remaining -= now - start;
        job.hostId = ++this.nextHostId;
        this.send({ type: 'host_call', id, hostId: job.hostId, name, args });
        return;
      }
      const data = job.snapshot ? validateWire(JSON.parse(readText(thread, -1))) : undefined;
      if (data && data[0] !== 'table') throw new Error('Snapshot must return an ordinary Lua table.');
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
  else if (message.type === 'cancel') worker?.cancel(message.id);
  else if (message.type === 'shutdown') { worker?.close(); process.exit(0); }
});
process.on('disconnect', () => process.exit(0));
