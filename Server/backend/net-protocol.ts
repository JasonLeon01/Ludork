import type { WireValue } from './wire.ts';

export type NetRequest = { type: 'snapshot'; id: string; module: string; params: WireValue } | { type: 'rpc'; id: string; module: string; name: string; args: WireValue[] };
export type InternalRequest =
  | { type: 'connect'; module: string }
  | { type: 'disconnect'; module: string; reason: string }
  | { type: 'tick'; module: string; deltaSeconds: number }
  | { type: 'timer'; module: string; timerId: number }
  | { type: 'message' | 'start'; module: string; source: string; data: WireValue }
  | { type: 'lost'; module: string; source: string };
export interface Invocation { request: NetRequest | InternalRequest; sessionId: string; peer: string | undefined }
export interface OnlineSession { sessionId: string; peerAddress: string }
export interface NetEvent {
  kind: 'send' | 'broadcast' | 'multicast' | 'publish' | 'join' | 'leave';
  targets: string[];
  frame?: Buffer;
}
export interface LuaReply { data?: WireValue; events: NetEvent[] }
export interface Failure { code: string; message: string; retryAfterSeconds?: number }
