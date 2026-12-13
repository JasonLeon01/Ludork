import { readFile } from 'node:fs/promises';
import { createHash, randomBytes, scryptSync } from 'node:crypto';
import { trustedProxies } from './client-address.ts';
import { fileURLToPath } from 'node:url';
import { join } from 'node:path';
import { hasControlCharacters, projectIdentifier } from './identity.ts';
import type { IncomingHttpHeaders } from 'node:http';

const defaults = {
  maxRequests: 4096, maxRequestBytes: 32 * 1024 * 1024, maxInFlight: 64,
  mainMemoryMiB: 128, childMemoryMiB: 64, maxChildren: 4,
  cacheMiB: 64, maxEvents: 1024, maxEventBytes: 8 * 1024 * 1024
};
export type RuntimeLimits = typeof defaults;

export function runtimeLimits(value: unknown): RuntimeLimits {
  const result = { ...defaults };
  if (value === undefined) return result;
  if (!value || typeof value !== 'object' || Array.isArray(value)) throw new Error('Invalid project runtime settings.');
  for (const [key, item] of Object.entries(value)) {
    if (!Object.hasOwn(result, key) || typeof item !== 'number' || !Number.isSafeInteger(item) ||
        item < (key === 'maxChildren' ? 0 : 1) || item > (key.endsWith('MiB') ? 2048 : 0x7fffffff)) {
      throw new Error('Invalid project runtime limit: ' + key);
    }
    result[key as keyof RuntimeLimits] = item;
  }
  return result;
}

export interface ProjectConfig {
  runtime?: Partial<RuntimeLimits>;
  keyHash: string;
  passwordSalt: string;
  passwordHash: string;
  trustedProxies?: string[];
  luaEntry?: string;
}

export interface ServerConfig extends ProjectConfig {
  version: 1;
  project: string;
  gamePort: number;
  managementPort: number;
}

const localPorts = { gamePort: 6666, managementPort: 3333 };

export const root = fileURLToPath(new URL('../', import.meta.url));
export const localProject = process.send && process.argv[2] === '--local' ? projectIdentifier(process.argv[3]) : undefined;
export const listenAddress = localProject ? '127.0.0.1' : '0.0.0.0';
export const configPath = join(root, 'config', 'project.json');
export const dataPath = localProject ? join(root, '../../data') : join(root, 'data');
export const projectsPath = join(root, 'projects');

export function allowLocalRequest(headers: IncomingHttpHeaders, port: number, websocket = false): boolean {
  if (!localProject) return true;
  const { host, origin } = headers;
  if (host !== `127.0.0.1:${port}` && host !== `localhost:${port}`) return false;
  if (headers['sec-fetch-site'] === 'cross-site') return false;
  if (origin === undefined) return true;
  if (websocket) return origin === `ws://${host}` || origin === `http://${host}`;
  return origin === `http://127.0.0.1:${localPorts.managementPort}` || origin === `http://localhost:${localPorts.managementPort}`
    || (origin === 'null' && headers['sec-fetch-site'] === 'same-origin');
}

export function luaEntry(value: unknown): string {
  const entry = value === undefined ? 'Main.lua' : value;
  if (typeof entry !== 'string' || !entry.isWellFormed() || !entry.endsWith('.lua') || Buffer.byteLength(entry) > 512 || entry.split('/').some(part => !part || part === '.' || part === '..') || entry.includes('\\') || entry.includes(':') || hasControlCharacters(entry)) throw new Error('luaEntry must be a relative Lua file path inside the project directory.');
  return entry;
}

function port(value: unknown, label: string): number {
  if (typeof value !== 'number' || !Number.isInteger(value) || value < 1 || value > 65535) {
    throw new Error(label + ' must be an integer between 1 and 65535.');
  }
  return value;
}

function ports(game: unknown, management: unknown) {
  const gamePort = port(game, 'Game port');
  const managementPort = port(management, 'Management port');
  if (gamePort === managementPort) throw new Error('Game and management ports must be different.');
  return { gamePort, managementPort };
}

export function deploymentConfig(project: string, key: unknown, password: unknown,
  gamePort: unknown, managementPort: unknown, existing?: ServerConfig): ServerConfig {
  projectIdentifier(project);
  if (existing && existing.project !== project) throw new Error('Use a separate directory for a different project.');
  const listeners = ports(gamePort, managementPort);
  if (typeof key !== 'string' || !/^[!-~]{1,4096}$/.test(key)) throw new Error('The key must contain 1-4096 visible ASCII characters without spaces.');
  if (typeof password !== 'string' || !password || !password.isWellFormed() || Buffer.byteLength(password, 'utf8') > 4096 || hasControlCharacters(password)) throw new Error('Password must contain 1-4096 UTF-8 bytes without control characters.');
  const salt = randomBytes(16);
  return {
    version: 1, project, ...listeners,
    keyHash: createHash('sha256').update(key).digest('hex'),
    passwordSalt: salt.toString('hex'),
    passwordHash: scryptSync(password, salt, 64).toString('hex'),
    trustedProxies: trustedProxies(existing?.trustedProxies),
    luaEntry: luaEntry(existing?.luaEntry),
    runtime: runtimeLimits(existing?.runtime)
  };
}

export async function loadConfig(): Promise<ServerConfig> {
  if (localProject) return {
    version: 1, project: localProject, ...localPorts,
    keyHash: '', passwordSalt: '', passwordHash: '',
    runtime: runtimeLimits(process.env.LUDORK_LOCAL_RUNTIME === undefined ? undefined : JSON.parse(process.env.LUDORK_LOCAL_RUNTIME)),
    trustedProxies: []
  };
  const parsed: unknown = JSON.parse(await readFile(configPath, 'utf8'));
  if (!parsed || typeof parsed !== 'object' || !('version' in parsed) || parsed.version !== 1) {
    throw new Error('Invalid project configuration. Run deploy again.');
  }
  const config = parsed as ServerConfig;
  projectIdentifier(config.project);
  ports(config.gamePort, config.managementPort);
  if (!/^[a-f0-9]{64}$/.test(config.keyHash) || !/^[a-f0-9]{32}$/.test(config.passwordSalt)
      || !/^[a-f0-9]{128}$/.test(config.passwordHash)) {
    throw new Error('Invalid project configuration. Run deploy again.');
  }
  config.trustedProxies = trustedProxies(config.trustedProxies);
  config.luaEntry = luaEntry(config.luaEntry);
  config.runtime = runtimeLimits(config.runtime);
  return config;
}
