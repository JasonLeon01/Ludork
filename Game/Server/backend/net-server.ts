import { randomUUID } from 'node:crypto';
import { join } from 'node:path';
import type { Server } from 'node:http';
import { WebSocket, WebSocketServer } from 'ws';
import { ApiError } from './errors.ts';
import { encodeName } from './identity.ts';
import { jsonObject, parseJson } from './json.ts';
import { invalid, maxFrameBytes } from './wire.ts';
import { clientAddress, proxyAddresses } from './client-address.ts';
import type { BlockList } from 'node:net';
import { AccessLimits } from './access-limits.ts';
import { protocolVersion } from './net-protocol.generated.ts';
import { decodeRequest, errorFrame, successFrame } from './net-protocol.ts';
import { allowLocalRequest, localProject, root } from './config.ts';
import type { ServerConfig } from './config.ts';
import type { Authentication } from './authentication.ts';
import type { LuaServices } from './lua-services.ts';
import type { NetRequest } from './net-protocol.ts';
import { LuaProject } from './lua-project.ts';
import type { LuaProjectStatus } from './lua-project.ts';

export interface ProjectRuntimeStatus {
  uptimeSeconds: number;
  onlineSessions: number;
  boundSessions: number;
  sendFailures: number;
  lua: LuaProjectStatus;
}

interface Session { socket: WebSocket; pending: Set<string>; active: number; bytes: number; alive: boolean; ready: boolean;
  reset?: { token: string; modules: Set<string>; timer: NodeJS.Timeout } }

export class NetServer {
  private readonly config: ServerConfig;
  private readonly proxies: BlockList;
  private readonly upgrades = new AccessLimits(2048, 8);
  private readonly auth: Authentication;
  private readonly project: LuaProject;
  private readonly sessions = new Map<string, Session>();
  private readonly sockets = new WebSocketServer({ noServer: true, maxPayload: maxFrameBytes, perMessageDeflate: false });
  private readonly heartbeat: ReturnType<typeof setInterval>;
  private readonly startedAt = Date.now();

  constructor(config: ServerConfig, auth: Authentication, services: LuaServices, projectsDirectory: string) {
    this.config = config;
    this.auth = auth;
    const directory = localProject ? join(root, 'lua') : join(projectsDirectory, encodeName(config.project));
    this.proxies = proxyAddresses(config.trustedProxies ?? []);
    this.project = new LuaProject(config.project, config, directory, services);
    this.heartbeat = setInterval(() => {
      for (const session of this.sessions.values()) {
        if (!session.alive) { session.socket.terminate(); continue; }
        session.alive = false; session.socket.ping();
      }
    }, 30_000);
    this.heartbeat.unref();
  }

  async start(): Promise<void> {
    await this.project.start();
  }

  attach(server: Server): void {
    server.on('upgrade', (request, socket, head) => {
      try {
        if (!allowLocalRequest(request.headers, this.config.gamePort, true)) throw new ApiError(401, 'AuthenticationFailed', 'Only local requests are permitted.');
        if (request.url !== '/api/v1/net') invalid('The WebSocket endpoint does not exist.');
        const peer = request.socket.remoteAddress;
        if (!peer) invalid('Missing TCP peer address.');
        const chain = request.headers['x-forwarded-for'];
        const client = clientAddress(peer, Array.isArray(chain) ? chain.join(',') : chain, this.proxies);
        this.upgrades.admit(client);
        this.sockets.handleUpgrade(request, socket, head, webSocket => this.connected(webSocket, peer, client));
      } catch (error) {
        const status = error instanceof ApiError ? error.status : 400;
        socket.end(`HTTP/1.1 ${status} ${status === 401 ? 'Unauthorized' : status === 429 ? 'Too Many Requests' : 'Bad Request'}\r\nConnection: close\r\nContent-Length: 0\r\n\r\n`);
      }
    });
  }

  private send(session: Session, message: unknown): void {
    if (session.socket.readyState !== WebSocket.OPEN) return;
    const text = Buffer.isBuffer(message) ? message : JSON.stringify(message);
    const bytes = Buffer.byteLength(text);
    if (bytes > maxFrameBytes) invalid('The complete response exceeds 2 MiB. Request a smaller snapshot.');
    if (session.socket.bufferedAmount + bytes > 8 * 1024 * 1024) { session.socket.close(1013, 'The outgoing queue is full.'); return; }
    session.socket.send(text, { binary: Buffer.isBuffer(text) });
  }

  private reset(session: Session, scope: 'project' | 'child', modules: string[]): void {
    clearTimeout(session.reset?.timer);
    const token = randomUUID();
    session.reset = { token, modules: new Set(modules), timer: setTimeout(() => {
      session.socket.close(1013, 'Reset was not acknowledged.');
    }, 10000) };
    this.send(session, { type: 'reset', scope, modules, token });
  }

  private connected(socket: WebSocket, peer: string, client: string): void {
    const id = randomUUID();
    let session: Session | undefined;
    const authenticationDeadline = setTimeout(() => socket.close(4401, 'Project authentication timed out.'), 10_000);
    authenticationDeadline.unref();
    socket.on('pong', () => { if (session) session.alive = true; });
    socket.on('close', code => {
      clearTimeout(authenticationDeadline);
      clearTimeout(session?.reset?.timer);
      this.sessions.delete(id);
      if (session) void this.project.disconnect(id, String(code));
    });
    socket.on('error', () => {
      if (socket.readyState !== WebSocket.CLOSING) socket.terminate();
    });
    socket.on('message', (bytes, binary) => {
      if (socket.readyState !== WebSocket.OPEN) return;
      const buffer = Array.isArray(bytes) ? Buffer.concat(bytes) : Buffer.isBuffer(bytes) ? bytes : Buffer.from(bytes);
      if (!session) {
        if (binary || buffer.length > 32768) { socket.close(4401, 'A text authentication frame is required.'); return; }
        try {
          const payload = jsonObject(parseJson(buffer.toString('utf8')));
          if (payload.type !== 'auth') throw new ApiError(401, 'AuthenticationFailed', 'Project credentials are invalid.');
          this.auth.verifyKey(payload.key);
          clearTimeout(authenticationDeadline);
          session = { socket, active: 0, pending: new Set(), bytes: 0, alive: true, ready: false };
          this.sessions.set(id, session);
          const current = session;
          void this.project.connect(id, {
            peer, clientAddress: client, ready: false,
            send: (frame, child) => {
              if (!current.reset || (current.reset.modules.size && !child)) this.send(current, frame);
            },
            reset: (scope, modules) => this.reset(current, scope, modules)
          }, () => {
            current.ready = true;
            this.send(current, { type: 'ready', version: protocolVersion });
          }).catch(() => socket.close(1011, 'The session could not be initialised.'));
        } catch { socket.close(4401, 'Project authentication failed.'); }
        return;
      }
      if (!session.ready) { socket.close(1008, 'Wait for session readiness.'); return; }
      if (!binary) {
        try {
          if (buffer.length > 1024) invalid('Invalid reset acknowledgement.');
          const payload = jsonObject(parseJson(buffer.toString('utf8')));
          if (payload.type !== 'reset_ack' || typeof payload.token !== 'string') invalid('Expected reset acknowledgement.');
          if (session.reset && session.reset.token === payload.token) {
            clearTimeout(session.reset.timer);
            session.reset = undefined;
          }
        } catch { socket.close(1003, 'Business messages require binary frames.'); }
        return;
      }
      void this.request(session, id, buffer);
    });
  }

  private async request(session: Session, sessionId: string, bytes: Buffer): Promise<void> {
    const project = this.project;
    let request: NetRequest;
    try { request = decodeRequest(bytes); }
    catch { session.socket.close(1008, 'Invalid message header.'); return; }
    const id = request.type === 'send' ? undefined : request.id;
    if (id && session.pending.has(id)) { session.socket.close(1008, 'Duplicate pending request ID.'); return; }
    let admitted = false;
    try {
      if (session.reset && (!session.reset.modules.size || session.reset.modules.has(request.module))) {
        throw new ApiError(503, 'ServerFailure', 'The session must acknowledge the reset.');
      }
      if (session.active >= 256 || session.bytes + bytes.length > 8 * 1024 * 1024) {
        throw new ApiError(429, 'RateLimited', 'The connection request queue is full.', 1);
      }
      if (id) session.pending.add(id);
      ++session.active;
      session.bytes += bytes.length;
      admitted = true;
      await project.request(sessionId, request, bytes.length, request.type === 'send' ? undefined :
        data => this.send(session, successFrame(request, data)));
    } catch (error) {
      if (!id) { project.messageFailed(error); return; }
      const failure = error instanceof ApiError ? error : new ApiError(500, 'ServerFailure', 'The server could not complete the request.');
      this.send(session, errorFrame(id, failure));
    } finally {
      if (admitted) {
        if (id) session.pending.delete(id);
        --session.active;
        session.bytes -= bytes.length;
      }
    }
  }

  projectStatus(): ProjectRuntimeStatus {
    const runtime = this.project;
    return {
      uptimeSeconds: Math.max(0, Math.floor((Date.now() - this.startedAt) / 1000)),
      onlineSessions: runtime.online, boundSessions: runtime.authenticated, sendFailures: runtime.sendFailures,
      lua: runtime.status()
    };
  }

  async close(): Promise<void> {
    clearInterval(this.heartbeat);
    for (const socket of this.sockets.clients) socket.terminate();
    this.sessions.clear();
    this.sockets.close();
    await this.project.close();
  }
}
