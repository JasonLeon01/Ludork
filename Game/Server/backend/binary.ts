import { isUtf8 } from 'node:buffer';
import { tag } from './net-protocol.generated.ts';
import { invalid, maxDepth, maxFrameBytes, maxNodes, networkName } from './wire.ts';
import type { WireValue } from './wire.ts';

export { tag };

export function asBuffer(value: Uint8Array): Buffer {
  return Buffer.from(value.buffer, value.byteOffset, value.byteLength);
}

export function checkValueLimits(nodes: number, depth: number): void {
  if (nodes > maxNodes || depth > maxDepth) invalid('Lua data exceeds the depth or node limit.');
}

export class Reader {
  private readonly data: Buffer;
  private offset = 0;
  private nodes = 0;

  constructor(data: Buffer, limit = maxFrameBytes) {
    if (data.length > limit) invalid('Binary message exceeds the byte limit.');
    this.data = data;
  }

  private take(length: number): number {
    const start = this.offset;
    if (length > this.data.length - start) invalid('Truncated binary message.');
    this.offset += length;
    return start;
  }

  u8(): number { return this.data[this.take(1)]; }
  u32(): number { return this.data.readUInt32LE(this.take(4)); }
  i64(): bigint { return this.data.readBigInt64LE(this.take(8)); }

  f64(): number {
    const value = this.data.readDoubleLE(this.take(8));
    if (!Number.isFinite(value)) invalid('Only finite numbers are accepted.');
    return value;
  }

  name(): string {
    const start = this.take(this.u8());
    return networkName(this.data.toString('latin1', start, this.offset), 'Network name');
  }

  bytes(): Buffer {
    const start = this.take(this.u32());
    return this.data.subarray(start, this.offset);
  }

  text(): string {
    const bytes = this.bytes();
    if (!isUtf8(bytes)) invalid('Expected UTF-8 text.');
    return bytes.toString('utf8');
  }

  raw(): Buffer {
    const start = this.offset;
    this.offset = this.data.length;
    return this.data.subarray(start);
  }

  end(): void {
    if (this.offset !== this.data.length) invalid('Unexpected trailing bytes.');
  }

  tag(depth: number, key: boolean): number {
    checkValueLimits(++this.nodes, depth);
    const type = this.u8();
    if (type > tag.table || (key && type === tag.table) || (depth && type === tag.nil)) invalid('Invalid Lua value or key.');
    return type;
  }

  count(nodesPerItem: 1 | 2): number {
    const count = this.u32();
    if (count * nodesPerItem > Math.min(maxNodes - this.nodes, this.data.length - this.offset)) invalid('Invalid Lua item count.');
    return count;
  }

  value(): Buffer {
    const start = this.offset;
    this.visit(0, false);
    return this.data.subarray(start, this.offset);
  }

  // Only management responses need the tagged JSON representation. Storage
  // validation and host argument slicing can walk the same stream without it.
  wire(): WireValue { return this.visit(0, true)!; }

  private visit(depth: number, convert: boolean, keys?: Set<unknown>): WireValue | undefined {
    const type = this.tag(depth, !!keys);
    const key = (value: unknown): void => {
      if (!keys) return;
      if (keys.has(value)) invalid('Duplicate Lua-equivalent table keys.');
      keys.add(value);
    };
    switch (type) {
      case tag.nil: return convert ? ['nil'] : undefined;
      case tag.no:
      case tag.yes:
        key(type === tag.yes);
        return convert ? ['bool', type === tag.yes] : undefined;
      case tag.int: {
        const value = this.i64();
        key(value);
        return convert ? ['int', value.toString()] : undefined;
      }
      case tag.float: {
        const value = this.f64();
        key(Number.isInteger(value) ? BigInt(value) : value);
        return convert ? ['float', Object.is(value, -0) ? '-0' : String(value)] : undefined;
      }
      case tag.bytes: {
        const bytes = this.bytes();
        if (keys) key(bytes.toString('latin1'));
        return convert ? ['string', bytes.toString('base64')] : undefined;
      }
      default: {
        const count = this.count(2);
        const seen = new Set<unknown>();
        const entries: [WireValue, WireValue][] | undefined = convert ? [] : undefined;
        for (let i = 0; i < count; ++i) {
          const name = this.visit(depth + 1, convert, seen);
          const item = this.visit(depth + 1, convert);
          entries?.push([name!, item!]);
        }
        return entries ? ['table', entries] : undefined;
      }
    }
  }
}

export function validateValue(value: Buffer): void {
  const reader = new Reader(value);
  reader.value();
  reader.end();
}

export function toWire(value: Buffer): WireValue {
  const reader = new Reader(value);
  const result = reader.wire();
  reader.end();
  return result;
}

export class Writer {
  private data: Buffer;
  private readonly limit: number;
  private offset = 0;

  constructor(limit = maxFrameBytes) {
    this.limit = limit;
    this.data = Buffer.allocUnsafe(Math.min(128, limit));
  }

  private reserve(length: number): number {
    const start = this.offset;
    const end = start + length;
    if (end > this.limit) invalid('Binary message exceeds the byte limit.');
    if (end > this.data.length) {
      const next = Buffer.allocUnsafe(Math.min(this.limit, Math.max(end, this.data.length * 2)));
      this.data.copy(next, 0, 0, start);
      this.data = next;
    }
    this.offset = end;
    return start;
  }

  u8(value: number): this {
    const offset = this.reserve(1);
    this.data.writeUInt8(value, offset);
    return this;
  }

  u32(value: number): this {
    const offset = this.reserve(4);
    this.data.writeUInt32LE(value, offset);
    return this;
  }

  i64(value: bigint): this {
    const offset = this.reserve(8);
    this.data.writeBigInt64LE(value, offset);
    return this;
  }

  f64(value: number): this {
    if (!Number.isFinite(value)) invalid('Only finite numbers are accepted.');
    const offset = this.reserve(8);
    this.data.writeDoubleLE(value, offset);
    return this;
  }

  raw(bytes: Buffer): this {
    const offset = this.reserve(bytes.length);
    this.data.set(bytes, offset);
    return this;
  }

  bytes(bytes: Buffer): this { return this.u32(bytes.length).raw(bytes); }

  name(value: string): this {
    networkName(value, 'Network name');
    this.u8(value.length);
    const offset = this.reserve(value.length);
    this.data.write(value, offset, 'ascii');
    return this;
  }

  text(value: string): this { return this.bytes(Buffer.from(value, 'utf8')); }

  scalar(value: null | boolean | bigint | number | string | Buffer): this {
    if (value === null) return this.u8(tag.nil);
    if (typeof value === 'boolean') return this.u8(value ? tag.yes : tag.no);
    if (typeof value === 'bigint') return this.u8(tag.int).i64(value);
    if (typeof value === 'number') return this.u8(tag.float).f64(value);
    this.u8(tag.bytes);
    return typeof value === 'string' ? this.text(value) : this.bytes(value);
  }

  beginTable(): number {
    this.u8(tag.table);
    return this.reserve(4);
  }

  endTable(offset: number, count: number): void { this.data.writeUInt32LE(count, offset); }

  end(): Buffer { return this.data.subarray(0, this.offset); }
}
