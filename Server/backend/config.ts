import { readFile } from 'node:fs/promises';
import { createHash, randomBytes, scryptSync } from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { join } from 'node:path';
import { hasControlCharacters, projectIdentifier } from './identity.ts';
import type { IncomingHttpHeaders } from 'node:http';

const defaults = {
  maxRequests: 4096, maxRequestBytes: 32 * 1024 * 1024, maxInFlight: 64,
  mainMemoryMiB: 128, childMemoryMiB: 64, maxChildren: 4,
  maxEvents: 1024, maxEventBytes: 8 * 1024 * 1024
};
export type RuntimeLimits = typeof defaults;

export function runtimeLimits(value: unknown): RuntimeLimits {
  const result = { ...defaults };
  if (value === undefined) return result;
  if (!value || typeof value !== 'object' || Array.isArray(value)) throw new Error('Invalid project runtime settings.');
  for (const [key, item] of Object.entries(value)) {
    if (!Object.hasOwn(result, key) || typeof item !== 'number' || !Number.isSafeInteger(item) ||
        item < (key === 'maxChildren' ? 0 : 1) || item > (key.endsWith('MemoryMiB') ? 2048 : 0x7fffffff)) {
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
  ipWriteIntervalSeconds?: number;
  luaEntry?: string;
  hosts?: string[];
}

export interface ServerConfig {
  version: 1;
  projects: Record<string, ProjectConfig>;
}

export const root = fileURLToPath(new URL('../', import.meta.url));
export const localProject = process.send && process.argv[2] === '--local' ? projectIdentifier(process.argv[3]) : undefined;
export const listenAddress = localProject ? '127.0.0.1' : '0.0.0.0';
export const configPath = join(root, 'config', 'projects.json');
export const dataPath = localProject ? join(root, '../../data') : join(root, 'data');
export const projectsPath = join(root, 'projects');

export function allowLocalRequest(headers: IncomingHttpHeaders, port: number, websocket = false): boolean {
  if (!localProject) return true;
  const { host, origin } = headers;
  if (host !== `127.0.0.1:${port}` && host !== `localhost:${port}`) return false;
  if (headers['sec-fetch-site'] === 'cross-site') return false;
  if (origin === undefined) return true;
  if (websocket) return origin === `ws://${host}` || origin === `http://${host}`;
  return origin === 'http://127.0.0.1:3333' || origin === 'http://localhost:3333'
    || (origin === 'null' && headers['sec-fetch-site'] === 'same-origin');
}

export function luaEntry(value: unknown): string {
  const entry = value === undefined ? 'Main.lua' : value;
  if (typeof entry !== 'string' || !entry.isWellFormed() || !entry.endsWith('.lua') || Buffer.byteLength(entry) > 512 || entry.split('/').some(part => !part || part === '.' || part === '..') || entry.includes('\\') || entry.includes(':') || hasControlCharacters(entry)) throw new Error('luaEntry must be a relative Lua file path inside the project directory.');
  return entry;
}

export function ipWriteIntervalSeconds(value: unknown): number {
  const interval = value === undefined ? 180 : value;
  if (typeof interval !== 'number' || !Number.isSafeInteger(interval) || interval < 0) {
    throw new Error('ipWriteIntervalSeconds must be a nonnegative safe integer.');
  }
  return interval;
}

export function hosts(value: unknown): string[] {
  const list = value === undefined ? [] : value;
  const label = /^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$/;
  if (!Array.isArray(list) || list.some(host => typeof host !== 'string' || host.length > 253 || !host.split('.').every(part => label.test(part)))) {
    throw new Error('hosts must list lowercase hostnames without a scheme or port.');
  }
  return list;
}

export function projectHosts(config: ServerConfig): Map<string, string> {
  const result = new Map<string, string>();
  for (const [name, project] of Object.entries(config.projects)) for (const host of project.hosts ?? []) result.set(host, name);
  return result;
}

export function deploymentConfig(key: unknown, password: unknown, existing?: ProjectConfig): ProjectConfig {
  if (typeof key !== 'string' || !/^[!-~]{1,4096}$/.test(key)) throw new Error('The key must contain 1-4096 visible ASCII characters without spaces.');
  if (typeof password !== 'string' || !password || !password.isWellFormed() || Buffer.byteLength(password, 'utf8') > 4096 || hasControlCharacters(password)) throw new Error('Password must contain 1-4096 UTF-8 bytes without control characters.');
  const salt = randomBytes(16);
  return {
    keyHash: createHash('sha256').update(key).digest('hex'),
    passwordSalt: salt.toString('hex'),
    passwordHash: scryptSync(password, salt, 64).toString('hex'),
    ipWriteIntervalSeconds: ipWriteIntervalSeconds(existing?.ipWriteIntervalSeconds),
    luaEntry: luaEntry(existing?.luaEntry),
    hosts: hosts(existing?.hosts),
    runtime: runtimeLimits(existing?.runtime)
  };
}

export function hostName(header: string | undefined): string {
  return (header ?? '').toLowerCase().replace(/:\d*$/, '');
}

export async function loadConfig(): Promise<ServerConfig> {
  if (localProject) return { version: 1, projects: { [localProject]: {
    keyHash: '', passwordSalt: '', passwordHash: '',
    runtime: runtimeLimits(process.env.LUDORK_LOCAL_RUNTIME === undefined ? undefined : JSON.parse(process.env.LUDORK_LOCAL_RUNTIME)),
    ipWriteIntervalSeconds: ipWriteIntervalSeconds(undefined)
  } } };
  const parsed: unknown = JSON.parse(await readFile(configPath, 'utf8'));
  if (!parsed || typeof parsed !== 'object' || !('version' in parsed) || parsed.version !== 1 ||
      !('projects' in parsed) || !parsed.projects || typeof parsed.projects !== 'object') {
    throw new Error('Invalid project configuration. Run deploy again.');
  }
  const config = parsed as ServerConfig;
  if (Object.keys(config.projects).length === 0) throw new Error('No projects configured. Run deploy first.');
  const boundHosts = new Set<string>();
  for (const [name, project] of Object.entries(config.projects)) {
    projectIdentifier(name);
    if (!project ||
        !/^[a-f0-9]{64}$/.test(project.keyHash) ||
        !/^[a-f0-9]{32}$/.test(project.passwordSalt) ||
        !/^[a-f0-9]{128}$/.test(project.passwordHash)) {
      throw new Error('Invalid project configuration. Run deploy again.');
    }
    project.ipWriteIntervalSeconds = ipWriteIntervalSeconds(project.ipWriteIntervalSeconds);
    project.luaEntry = luaEntry(project.luaEntry);
    project.hosts = hosts(project.hosts);
    project.runtime = runtimeLimits(project.runtime);
    for (const host of project.hosts) {
      if (boundHosts.has(host)) throw new Error('Each host can belong to only one project.');
      boundHosts.add(host);
    }
  }
  return config;
}
