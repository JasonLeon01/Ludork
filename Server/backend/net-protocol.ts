import { Reader, Writer } from './binary.ts';
import { invalid } from './wire.ts';

export type NetRequest =
  | { type: 'snapshot'; id: string; module: string; params: Buffer }
  | { type: 'rpc'; id: string; module: string; name: string; args: Buffer }
  | { type: 'send'; module: string; name: string; args: Buffer };
export type InternalRequest =
  | { type: 'connect'; module: string }
  | { type: 'disconnect'; module: string; reason: string }
  | { type: 'tick'; module: string; deltaSeconds: number }
  | { type: 'timer'; module: string; timerId: number }
  | { type: 'message' | 'start'; module: string; source: string; data: Buffer }
  | { type: 'lost'; module: string; source: string };
export interface Invocation {
  request: NetRequest | InternalRequest;
  sessionId: string;
  peer: string | undefined;
  accountId?: string;
  clientAddress?: string;
}
export interface OnlineSession { sessionId: string; peerAddress: string; clientAddress?: string; accountId?: string }
export interface NetEvent {
  kind: 'send' | 'broadcast' | 'multicast' | 'publish' | 'join' | 'leave';
  targets: string[];
  frame?: Buffer;
}
export interface LuaReply { data?: Buffer; events: NetEvent[] }
export interface Failure { code: string; message: string; retryAfterSeconds?: number }

export function decodeRequest(bytes: Buffer): NetRequest {
  const input = new Reader(bytes);
  const kind = input.u8();
  if (kind === 3) return { type: 'send', module: input.name(), name: input.name(), args: input.raw() };
  const id = input.name(), module = input.name();
  if (kind === 1) return { type: 'snapshot', id, module, params: input.raw() };
  if (kind === 2) return { type: 'rpc', id, module, name: input.name(), args: input.raw() };
  return invalid('Unknown request type.');
}

export function successFrame(request: Exclude<NetRequest, {type: 'send'}>, data: Buffer): Buffer {
  return new Writer().u8(request.type === 'snapshot' ? 4 : 5).name(request.id).raw(data).end();
}

export function errorFrame(id: string, failure: Failure): Buffer {
  const code = /^[A-Za-z][A-Za-z0-9]{0,63}$/.test(failure.code) ? failure.code : 'ServerFailure';
  const retry = Math.max(0, Math.min(0xffffffff, failure.retryAfterSeconds ?? 0));
  return new Writer().u8(6).name(id).name(code).text(failure.message.slice(0, 4096)).u32(retry).end();
}
