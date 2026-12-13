import { createHash, randomBytes, scrypt, timingSafeEqual } from 'node:crypto';
import { promisify } from 'node:util';
import type { Request } from 'express';
import type { ServerConfig } from './config.ts';
import { localProject } from './config.ts';
import { AccessLimits } from './access-limits.ts';
import { ApiError } from './errors.ts';

const derive = promisify(scrypt);
const sessionLifetime = 8 * 60 * 60 * 1000;

function hash(value: string): string { return createHash('sha256').update(value).digest('hex'); }
function matches(actual: string, expected: string): boolean {
  const left = Buffer.from(actual, 'hex');
  const right = Buffer.from(expected, 'hex');
  return left.length === right.length && timingSafeEqual(left, right);
}

export class Authentication {
  private readonly sessions = new Map<string, number>();
  private readonly config: ServerConfig;
  readonly cookieName: string;
  private readonly loginAttempts = new AccessLimits(10, 5000);
  private activeLogins = 0;
  private readonly timer: ReturnType<typeof setInterval>;

  constructor(config: ServerConfig) {
    this.config = config;
    this.cookieName = `ludork_${hash(config.project + '\0' + config.managementPort).slice(0, 16)}`;
    this.timer = setInterval(() => {
      const now = Date.now();
      for (const [key, expiresAt] of this.sessions) if (expiresAt <= now) this.sessions.delete(key);
    }, 30_000);
    this.timer.unref();
  }

  close(): void { clearInterval(this.timer); this.sessions.clear(); }

  verifyKey(key: unknown): void {
    if (typeof key !== 'string' || (localProject ? key !== '' : !/^[!-~]{1,4096}$/.test(key) || !matches(hash(key), this.config.keyHash))) {
      throw new ApiError(401, 'AuthenticationFailed', 'Project credentials are invalid.');
    }
  }

  async login(key: unknown, password: unknown): Promise<string> {
    this.verifyKey(key);
    const config = this.config;
    if (typeof password !== 'string' || (localProject ? password !== '' : !password || Buffer.byteLength(password, 'utf8') > 4096)) {
      throw new ApiError(401, 'AuthenticationFailed', 'Project credentials are invalid.');
    }
    if (!localProject) {
      if (this.activeLogins >= 2) throw new ApiError(429, 'RateLimited', 'Management authentication is busy.', 1);
      this.loginAttempts.admit(config.project);
      ++this.activeLogins;
      try {
        const derived = await derive(password, Buffer.from(config.passwordSalt, 'hex'), 64) as Buffer;
        if (!matches(derived.toString('hex'), config.passwordHash)) {
          throw new ApiError(401, 'AuthenticationFailed', 'Project credentials are invalid.');
        }
      } finally { --this.activeLogins; }
    }
    const raw = randomBytes(32).toString('base64url');
    this.sessions.set(hash(raw), Date.now() + sessionLifetime);
    return raw;
  }

  private sessionKey(request: Request): string {
    const name = this.cookieName;
    const raw = request.headers.cookie?.split(';').map(part => part.trim())
      .find(part => part.startsWith(`${name}=`))?.slice(name.length + 1);
    return raw ? hash(raw) : '';
  }

  verifySession(request: Request): void {
    const expiresAt = this.sessions.get(this.sessionKey(request));
    if (expiresAt === undefined || expiresAt <= Date.now()) {
      throw new ApiError(401, 'AuthenticationFailed', 'Sign in to view this project.');
    }
  }

  logout(request: Request): void { this.sessions.delete(this.sessionKey(request)); }

  cookieOptions(): { httpOnly: boolean; sameSite: 'strict'; path: string; maxAge: number } {
    return { httpOnly: true, sameSite: 'strict', path: '/api/v1/admin', maxAge: sessionLifetime };
  }
}
