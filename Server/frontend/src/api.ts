import type { LuaProjectStatus } from '../../backend/lua-project.ts';
import type { WireValue } from '../../backend/wire.ts';

export class ApiFailure extends Error {
  readonly status: number;
  constructor(status: number, message: string) { super(message); this.status = status; }
}

export interface ProjectSession {
  project: string;
}

export interface ProjectStatus extends ProjectSession {
  localMode: boolean;
  uptimeSeconds: number;
  lua: LuaProjectStatus;
  network: {
    onlineSessions: number;
    boundSessions: number;
    sendFailures: number;
  };
  policy: {
    trustedProxyCount: number;
    gamePort: number;
    managementPort: number;
  };
  storage: import('../../backend/storage.ts').ProjectStorageSummary;
}

export type CategoryDocumentResponse = import('../../backend/storage.ts').CategoryDocument;

export interface SearchMatch {
  account: string;
  category: string;
  field: string;
  path: string[];
  key: WireValue;
  value: WireValue;
  valueType: WireValue[0];
  entryCount?: number;
}

export interface SearchResponse {
  matches: SearchMatch[];
  scannedAccounts: number;
  scannedFiles: number;
  skippedFiles: number;
  truncated: boolean;
}

export async function request(path: string, options?: RequestInit): Promise<string> {
  const response = await fetch(`/api/v1/admin${path}`, {
    ...options, credentials: 'same-origin', headers: { 'X-Ludork-Admin': '1', ...options?.headers }
  });
  const text = await response.text();
  if (!response.ok) {
    let message = `Request failed (${response.status})`;
    try { message = (JSON.parse(text) as { message: string }).message || message; } catch { /* HTTP proxies may return a non-JSON error. */ }
    throw new ApiFailure(response.status, message);
  }
  return text;
}

export async function requestJson<T>(path: string, options?: RequestInit): Promise<T> {
  return JSON.parse(await request(path, options)) as T;
}

export function segment(value: string): string { return encodeURIComponent(value); }

export function queryString(params: Record<string, string | number | undefined>): string {
  const entries = Object.entries(params).filter(([, value]) => value !== undefined && value !== '');
  if (entries.length === 0) return '';
  return '?' + entries.map(([key, value]) => `${encodeURIComponent(key)}=${encodeURIComponent(String(value))}`).join('&');
}
