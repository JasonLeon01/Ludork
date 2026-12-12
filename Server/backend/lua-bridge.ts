import { isUtf8 } from 'node:buffer';
import { decorateFunction, LuaType } from 'wasmoon';
import type { LuaGlobal, LuaThread } from 'wasmoon';
import { Reader, tag, Writer } from './binary.ts';
import { ApiError } from './errors.ts';
import { identifier } from './identity.ts';
import type { NetEvent } from './net-protocol.ts';
import { invalid, maxDepth, maxFrameBytes, maxNodes, networkName } from './wire.ts';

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

function pushBytes(thread: LuaThread, value: Buffer): void {
  const module = thread.lua.module;
  const pointer = module._malloc(value.length);
  try {
    module.HEAPU8.set(value, pointer);
    module.ccall('lua_pushlstring', 'number', ['number', 'number', 'number'], [thread.address, pointer, value.length]);
  } finally { module._free(pointer); }
}

function pushValue(thread: LuaThread, reader: Reader, depth: number, key: boolean): void {
  const { lua, address } = thread;
  const type = reader.tag(depth, key);
  switch (type) {
    case tag.nil: lua.lua_pushnil(address); return;
    case tag.no:
    case tag.yes: lua.lua_pushboolean(address, type === tag.yes ? 1 : 0); return;
    case tag.int: lua.lua_pushinteger(address, reader.i64()); return;
    case tag.float: lua.lua_pushnumber(address, reader.f64()); return;
    case tag.bytes: pushBytes(thread, reader.bytes()); return;
    case tag.table: {
      const count = reader.count(2);
      lua.lua_createtable(address, 0, count);
      for (let i = 0; i < count; ++i) {
        pushValue(thread, reader, depth + 1, true);
        // Lua implements numeric key equivalence, including -0.0, without
        // rounding 64-bit integer keys through a JavaScript number.
        lua.lua_pushvalue(address, -1);
        if (lua.lua_rawget(address, -3) !== LuaType.Nil) invalid('Duplicate Lua-equivalent table keys.');
        thread.pop();
        pushValue(thread, reader, depth + 1, false);
        lua.lua_rawset(address, -3);
      }
    }
  }
}

function checkStack({ lua, address }: LuaThread): void {
  if (!lua.lua_checkstack(address, maxDepth * 2 + 16)) throw new Error('Insufficient Lua stack space.');
}

export function pushPayload(thread: LuaThread, field: 'params' | 'args' | 'data', source: Buffer): void {
  checkStack(thread);
  const reader = new Reader(source);
  const { lua, address } = thread;
  if (field === 'args') {
    const count = reader.count(1);
    lua.lua_createtable(address, count, 1);
    for (let i = 1; i <= count; ++i) {
      pushValue(thread, reader, 0, false);
      lua.lua_rawseti(address, -2, BigInt(i));
    }
    lua.lua_pushinteger(address, BigInt(count));
    lua.lua_setfield(address, -2, 'n');
  } else pushValue(thread, reader, 0, false);
  reader.end();
  lua.lua_setfield(address, -2, field);
}

function writeValues(thread: LuaThread, writer: Writer, count: number, packed: boolean): Buffer {
  checkStack(thread);
  const { lua, address } = thread;
  let nodes = 0;
  const active = new Set<number>();
  const write = (index: number, depth: number): void => {
    if (++nodes > maxNodes || depth > maxDepth) invalid('Lua data exceeds the depth or node limit.');
    switch (lua.lua_type(address, index)) {
      case LuaType.Nil: writer.u8(tag.nil); return;
      case LuaType.Boolean: writer.u8(lua.lua_toboolean(address, index) ? tag.yes : tag.no); return;
      case LuaType.Number:
        if (lua.lua_isinteger(address, index)) writer.u8(tag.int).i64(lua.lua_tointegerx(address, index, null));
        else writer.u8(tag.float).f64(lua.lua_tonumberx(address, index, null));
        return;
      case LuaType.String: writer.u8(tag.bytes).bytes(bytes(thread, index, maxFrameBytes)); return;
      case LuaType.Table: {
        const pointer = lua.lua_topointer(address, index);
        if (active.has(pointer) || lua.lua_getmetatable(address, index)) invalid('Metatables and cyclic tables cannot cross the network.');
        active.add(pointer);
        const offset = writer.beginTable();
        let entries = 0;
        lua.lua_pushnil(address);
        while (lua.lua_next(address, index)) {
          if (lua.lua_type(address, -2) === LuaType.Table) invalid('Table keys must be booleans, finite numbers or strings.');
          write(thread.getTop() - 1, depth + 1);
          write(thread.getTop(), depth + 1);
          thread.pop();
          ++entries;
        }
        writer.endTable(offset, entries);
        active.delete(pointer);
        return;
      }
      default: invalid('Only ordinary Lua values can cross the network.');
    }
  };
  const top = thread.getTop();
  if (packed) writer.u32(count);
  for (let i = top - count + 1; i <= top; ++i) write(i, 0);
  return writer.end();
}

export function encodeArgs(thread: LuaThread, count: number, writer = new Writer()): Buffer {
  return writeValues(thread, writer, count, true);
}

export function encodeSnapshot(thread: LuaThread, writer: Writer): Buffer {
  if (thread.lua.lua_type(thread.address, -1) !== LuaType.Table) throw new Error('Snapshot must return an ordinary Lua table.');
  return writeValues(thread, writer, 1, false);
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
  const frame = encodeArgs(thread, thread.getTop() - 4, new Writer().u8(7).name(module).name(event));
  return { kind, targets, frame };
}

export function installBridge(global: LuaGlobal, enqueue: (address: number, event: NetEvent) => void): void {
  const raw = { receiveThread: true, receiveArgsQuantity: true };
  global.set('__QueueEvent', decorateFunction((thread: LuaThread) => enqueue(thread.address, readEvent(thread)), raw));
}
