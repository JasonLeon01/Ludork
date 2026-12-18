import type { WireValue } from '../../backend/wire.ts';

export type ValueTypeFilter = 'all' | 'string' | 'number' | 'bool' | 'table';

export function quotedString(encoded: string): string {
  const bytes = Uint8Array.from(atob(encoded), character => character.charCodeAt(0));
  let text: string;
  try { text = new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(bytes); }
  catch {
    return '"' + Array.from(bytes, byte => byte >= 32 && byte < 127 && byte !== 34 && byte !== 92
      ? String.fromCharCode(byte) : `\\${String(byte).padStart(3, '0')}`).join('') + '"';
  }
  return '"' + Array.from(text, character => {
    if (character === '"' || character === '\\') return '\\' + character;
    const code = character.codePointAt(0)!;
    if (code < 32 || code === 127) return `\\${String(code).padStart(3, '0')}`;
    if (code >= 128 && code <= 159 || code === 0x2028 || code === 0x2029) return `\\u{${code.toString(16)}}`;
    return character;
  }).join('') + '"';
}

export function decodeDisplayString(encoded: string): string {
  const bytes = Uint8Array.from(atob(encoded), character => character.charCodeAt(0));
  try { return new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(bytes); }
  catch { return quotedString(encoded); }
}

export function formatScalar(value: WireValue): string {
  switch (value[0]) {
    case 'nil': return 'nil';
    case 'bool': return String(value[1]);
    case 'int': return value[1];
    case 'float': return /[.eE]/.test(value[1]) ? value[1] : value[1] + '.0';
    case 'string': return quotedString(value[1]);
    case 'table': return '{}';
  }
}

export function formatPath(path: readonly string[]): string {
  return path.map(segment => `[${segment}]`).join('');
}

export function matchesTypeFilter(value: WireValue, filter: ValueTypeFilter): boolean {
  if (filter === 'all') return true;
  if (filter === 'number') return value[0] === 'int' || value[0] === 'float';
  return value[0] === filter;
}

export function countNodes(value: WireValue): { topLevel: number; total: number } {
  let total = 0;
  const walk = (node: WireValue): void => {
    ++total;
    if (node[0] === 'table') {
      for (const [, child] of node[1]) walk(child);
    }
  };
  walk(value);
  return { topLevel: value[0] === 'table' ? value[1].length : 1, total };
}

export function formatLuaDocument(value: WireValue, maxLines = 4_000): { text: string; truncated: boolean } {
  const lines: string[] = [];
  let truncated = false;

  const push = (line: string): boolean => {
    if (lines.length >= maxLines) { truncated = true; return false; }
    lines.push(line);
    return true;
  };

  const render = (node: WireValue, indent: string, prefix: string, suffix: string): void => {
    if (truncated) return;
    if (node[0] !== 'table') {
      push(`${indent}${prefix}${formatScalar(node)}${suffix}`);
      return;
    }
    const entries = node[1];
    if (entries.length === 0) {
      push(`${indent}${prefix}{}${suffix}`);
      return;
    }
    if (!push(`${indent}${prefix}{`)) return;
    const childIndent = `${indent}  `;
    for (let index = 0; index < entries.length; ++index) {
      if (truncated) return;
      const [key, child] = entries[index];
      const comma = index + 1 < entries.length ? ',' : '';
      render(child, childIndent, `[${formatScalar(key)}] = `, comma);
    }
    push(`${indent}}${suffix}`);
  };

  render(value, '', 'return ', '');
  if (truncated) lines.push('-- ... output truncated for display; download to inspect full document');
  return { text: lines.join('\n'), truncated };
}

export function formatBytes(bytes: number): string {
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

export function formatUptime(seconds: number): string {
  if (seconds < 60) return `${seconds}s`;
  const minutes = Math.floor(seconds / 60);
  if (minutes < 60) return `${minutes}m ${seconds % 60}s`;
  const hours = Math.floor(minutes / 60);
  if (hours < 24) return `${hours}h ${minutes % 60}m`;
  const days = Math.floor(hours / 24);
  return `${days}d ${hours % 24}h`;
}

export function formatTimestamp(iso: string): string {
  const date = new Date(iso);
  if (Number.isNaN(date.getTime())) return iso;
  return date.toLocaleString('en-US', { month: 'short', day: 'numeric', hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: false });
}

export function avatarTone(name: string): number {
  let hash = 0;
  for (let index = 0; index < name.length; ++index) hash = (hash * 31 + name.charCodeAt(index)) % 6;
  return Math.abs(hash);
}
