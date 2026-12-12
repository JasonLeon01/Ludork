import { isUtf8 } from 'node:buffer';
import { decorateFunction, LuaRawResult, LuaType } from 'wasmoon';
import type { LuaGlobal, LuaThread } from 'wasmoon';
import { ApiError } from './errors.ts';
import { identifier } from './identity.ts';
import type { NetEvent } from './net-protocol.ts';
import { maxFrameBytes, networkName, validateArgs } from './wire.ts';

// Wasmoon's string conversions assume NUL-terminated UTF-8. Read a view into the
// Lua string instead and consume it before any call which can grow WASM memory.
function bytes({ lua, address }: LuaThread, index: number, maximum: number): Buffer {
  if (lua.lua_type(address, index) !== LuaType.String) throw new Error('A Lua string is required.');
  const length = Number(lua.lua_rawlen(address, index));
  if (length > maximum) throw new Error('The Lua string exceeds the size limit.');
  const pointer = lua.module.ccall('lua_tolstring', 'number', ['number', 'number', 'number'], [address, index, 0]);
  return Buffer.from(lua.module.HEAPU8.buffer, pointer, length);
}

export function readText(thread: LuaThread, index: number, maximum = maxFrameBytes): string {
  const data = bytes(thread, index, maximum);
  if (!isUtf8(data)) throw new Error('UTF-8 text is required.');
  return data.toString('utf8');
}

export function handlerError(thread: LuaThread): Error {
  const { lua, address } = thread;
  const kind = lua.lua_type(address, -1);
  if (kind === LuaType.Table) {
    // Probe only the public error fields. Looking up a missing field through
    // __index could run unprotected Lua after the coroutine has already failed.
    const field = (key: string): unknown => {
      thread.pushValue(key);
      const type = lua.lua_rawget(address, -2);
      const value = type === LuaType.String ? readText(thread, -1) : type === LuaType.Number ? thread.getValue(-1) : undefined;
      thread.pop();
      return value;
    };
    const code = field('code');
    const message = field('message');
    const retry = field('retryAfterSeconds');
    if (typeof code === 'string' && typeof message === 'string') {
      return new ApiError(500, /^[A-Za-z][A-Za-z0-9]{0,63}$/.test(code) ? code : 'ServerFailure', message,
        typeof retry === 'number' && Number.isSafeInteger(retry) && retry > 0 ? retry : undefined);
    }
  }
  if (kind === LuaType.String) return new Error(readText(thread, -1));
  if (kind === LuaType.Userdata) {
    const value = thread.getValue(-1);
    if (value instanceof Error) return value;
  }
  return new Error('The Lua handler failed.');
}

function encodeBytes(thread: LuaThread): string {
  return bytes(thread, 1, maxFrameBytes).toString('base64');
}

function decodeBytes(thread: LuaThread): LuaRawResult {
  const data = Buffer.from(readText(thread, 1), 'base64');
  const module = thread.lua.module;
  const pointer = module._malloc(data.length);
  try {
    module.HEAPU8.set(data, pointer);
    module.ccall('lua_pushlstring', 'number', ['number', 'number', 'number'], [thread.address, pointer, data.length]);
    return new LuaRawResult(1);
  } finally { module._free(pointer); }
}

function readTargets(thread: LuaThread): string[] {
  const { lua, address } = thread;
  if (lua.lua_type(address, 2) !== LuaType.Table) throw new Error('A target list is required.');
  const targets: string[] = [];
  let count = 0;
  lua.lua_pushnil(address);
  while (lua.lua_next(address, 2)) {
    if (!lua.lua_isinteger(address, -2)) throw new Error('Targets must be an array.');
    const index = Number(lua.lua_tointegerx(address, -2, null));
    if (index < 1 || index > 4096) throw new Error('A target list supports at most 4096 entries.');
    targets[index - 1] = readText(thread, -1, 128);
    ++count;
    thread.pop();
  }
  if (count !== targets.length) throw new Error('Targets must be an array.');
  return targets;
}

function sessionId(value: string): void {
  if (!/^[a-f0-9]{8}-(?:[a-f0-9]{4}-){3}[a-f0-9]{12}$/.test(value)) throw new Error('Invalid notification session.');
}

function readEvent(thread: LuaThread): NetEvent {
  const kind = readText(thread, 1, 16);
  const targets = readTargets(thread);
  if (kind === 'join' || kind === 'leave') {
    if (targets.length !== 2) throw new Error('Channel and session are required.');
    identifier(targets[0], 'Channel', 128);
    sessionId(targets[1]);
    return { kind, targets };
  }
  if (kind === 'publish') {
    for (const channel of targets) identifier(channel, 'Channel', 128);
  } else if (kind === 'send' || kind === 'multicast') {
    if (kind === 'send' && targets.length !== 1) throw new Error('One session is required.');
    targets.forEach(sessionId);
  } else if (kind !== 'broadcast' || targets.length !== 0) throw new Error('Invalid notification target.');
  const module = networkName(readText(thread, 3, 128), 'Module');
  const event = networkName(readText(thread, 4, 128), 'Event');
  const args = validateArgs(JSON.parse(readText(thread, 5)));
  const frame = Buffer.from(JSON.stringify({ type: 'event', module, event, args }));
  if (frame.length > maxFrameBytes) throw new Error('The complete event exceeds 2 MiB.');
  return { kind, targets, frame };
}

export function installBridge(global: LuaGlobal, enqueue: (address: number, event: NetEvent) => void): void {
  const raw = { receiveThread: true, receiveArgsQuantity: true };
  global.set('__EncodeBytes', decorateFunction(encodeBytes, raw));
  global.set('__DecodeBytes', decorateFunction(decodeBytes, raw));
  global.set('__QueueEvent', decorateFunction((thread: LuaThread) => enqueue(thread.address, readEvent(thread)), raw));
}
