import { Reader, Writer } from './binary.ts';
import { maxErrorCodeBytes, maxErrorMessageBytes, opcode } from './net-protocol.generated.ts';
import { invalid, maxFrameBytes } from './wire.ts';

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
  if (kind === opcode.send) return { type: 'send', module: input.name(), name: input.name(), args: input.raw() };
  const id = input.name(), module = input.name();
  if (kind === opcode.snapshot) return { type: 'snapshot', id, module, params: input.raw() };
  if (kind === opcode.rpc) return { type: 'rpc', id, module, name: input.name(), args: input.raw() };
  return invalid('Unknown request type.');
}

export function replyPayloadLimit(request: Invocation['request']): number {
  // One opcode byte and one length byte precede the ASCII request ID.
  return 'id' in request ? maxFrameBytes - 2 - request.id.length : maxFrameBytes;
}

export function successFrame(request: Exclude<NetRequest, {type: 'send'}>, data: Buffer): Buffer {
  const kind = request.type === 'snapshot' ? opcode.snapshotSuccess : opcode.rpcSuccess;
  return new Writer().u8(kind).name(request.id).raw(data).end();
}

export function eventWriter(module: string, event: string): Writer {
  return new Writer().u8(opcode.event).name(module).name(event);
}

export function failureCode(code: string): string {
  return code.length <= maxErrorCodeBytes && /^[A-Za-z][A-Za-z0-9]*$/.test(code) ? code : 'ServerFailure';
}

export function errorMessage(message: string): string {
  if (Buffer.byteLength(message, 'utf8') <= maxErrorMessageBytes) return message;
  const bytes = Buffer.allocUnsafe(maxErrorMessageBytes);
  const length = bytes.write(message, 'utf8');
  return bytes.toString('utf8', 0, length);
}

export function errorFrame(id: string, failure: Failure): Buffer {
  const retry = Math.max(0, Math.min(0xffffffff, failure.retryAfterSeconds ?? 0));
  return new Writer().u8(opcode.error).name(id).name(failureCode(failure.code)).text(errorMessage(failure.message)).u32(retry).end();
}
