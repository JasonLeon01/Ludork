import { isUtf8 } from 'node:buffer';
import { createHash, randomUUID } from 'node:crypto';
import { lstat, mkdir, mkdtemp, open, readFile, readdir, rename, writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { crc32 } from 'node:zlib';
import { validateValue } from './binary.ts';
import { systemCode } from './errors.ts';
import { identifier } from './identity.ts';
import type { StorageChange } from './storage.ts';
import type { Field, RecordData } from './storage-index.ts';
import { disk, readExactly, syncDirectory } from './storage-io.ts';
import { invalid, maxFrameBytes } from './wire.ts';

export const maxBatchFields = 256;
const maxBatchCategories = 64;
const maxFieldBytes = 1024 * 1024;
const maxRecordBytes = maxFrameBytes + 64;
const headerLength = 16;
const transactionStart = Buffer.from('LTXN');
const currentStart = Buffer.from('LUDSTORE');
const fileStart = Buffer.from('LUDSEGMT');
const nonce = '[0-9a-f]{32}';
const wal = new RegExp('^' + nonce + '[.]wal$');
const shard = new RegExp('^' + nonce + '-[0-9a-f][.]ldata$');
const temporary = new RegExp('^(?:tail|publish)-' + nonce + '$');

export interface Segment { name: string; bytes: number }
export interface Manifest { checkpoint: number; snapshot: Segment[]; sealed: Segment[]; active: string }
export interface Prepared { bytes: Buffer; fields: Field[] }

export function uniqueName(): string { return randomUUID().replaceAll('-', ''); }

function check(condition: unknown): asserts condition {
  if (!condition) throw new Error('Incomplete, damaged or unknown project storage. Keep the original data directory intact.');
}

function fileHeader(name: string): Buffer {
  return Buffer.concat([fileStart, createHash('sha256').update(name).digest()]);
}

export async function createSegment(directory: string, name: string): Promise<Segment> {
  const bytes = fileHeader(name);
  await disk(() => writeFile(join(directory, name), bytes, { flag: 'wx', mode: 0o600, flush: true }));
  return { name, bytes: bytes.length };
}

export async function publish(directory: string, manifest: Manifest): Promise<void> {
  const metadata = Buffer.from(JSON.stringify(manifest));
  const bytes = Buffer.concat([currentStart, createHash('sha256').update(metadata).digest(), metadata]);
  const temporary = join(directory, 'publish-' + uniqueName());
  await disk(async () => {
    await writeFile(temporary, bytes, { flag: 'wx', mode: 0o600, flush: true });
    await syncDirectory(directory);
    await rename(temporary, join(directory, 'CURRENT'));
    await syncDirectory(directory);
  });
}

export async function loadManifest(directory: string): Promise<Manifest> {
  const exists = await disk(async () => {
    try { check((await lstat(directory)).isDirectory()); return true; }
    catch (error) { if (systemCode(error) === 'ENOENT') return false; throw error; }
  });
  if (!exists) {
    const root = dirname(directory);
    const staging = await disk(async () => {
      await mkdir(root, { recursive: true, mode: 0o700 });
      return mkdtemp(join(root, '.initial-'));
    });
    const active = await createSegment(staging, uniqueName() + '.wal');
    const manifest = { checkpoint: 0, snapshot: [], sealed: [], active: active.name };
    await publish(staging, manifest);
    await disk(async () => { await rename(staging, directory); await syncDirectory(root); });
    return manifest;
  }

  return disk(async () => {
    const entries = await readdir(directory, { withFileTypes: true });
    // Skip only recognisable orphan files left by an interrupted rotation. Never
    // adopt a legacy account directory or erase unrecognised user data.
    for (const item of entries) {
      check(item.isFile() && (item.name === 'CURRENT' || wal.test(item.name) || shard.test(item.name) || temporary.test(item.name)));
    }
    const path = join(directory, 'CURRENT');
    check(entries.some(item => item.name === 'CURRENT') && (await lstat(path)).size <= 1024 * 1024);
    const bytes = await readFile(path);
    const data = bytes.subarray(40);
    check(bytes.subarray(0, 8).equals(currentStart) && bytes.subarray(8, 40).equals(createHash('sha256').update(data).digest()));
    const manifest: Manifest = JSON.parse(data.toString());
    check(Number.isSafeInteger(manifest?.checkpoint) && manifest.checkpoint >= 0 &&
      Array.isArray(manifest.snapshot) && manifest.snapshot.length <= 16 && Array.isArray(manifest.sealed) &&
      typeof manifest.active === 'string' && wal.test(manifest.active));
    const names = new Set([manifest.active]);
    for (const list of [manifest.snapshot, manifest.sealed]) {
      for (const segment of list) {
        const pattern = list === manifest.snapshot ? shard : wal;
        check(typeof segment?.name === 'string' && pattern.test(segment.name) && !names.has(segment.name));
        check(Number.isSafeInteger(segment.bytes) && segment.bytes >= 40);
        names.add(segment.name);
      }
    }
    return manifest;
  });
}

function validateTargets(fields: StorageChange[]): void {
  if (fields.length < 1 || fields.length > maxBatchFields) invalid('WriteBatch requires 1–256 field changes.');
  const categories = new Set<string>();
  const targets = new Set<string>();
  for (const { account, category, field } of fields) {
    const group = account + '\0' + category;
    categories.add(group);
    targets.add(group + '\0' + field);
  }
  if (categories.size > maxBatchCategories) invalid('WriteBatch cannot update more than 64 categories.');
  if (targets.size !== fields.length) invalid('A batch cannot update the same field twice.');
}

export function prepare(changes: StorageChange[]): Prepared {
  validateTargets(changes);
  let size = headerLength + 18;
  const fields = changes.map(({ account, category, field, value }) => {
    identifier(account, 'Account'); identifier(category, 'Category'); identifier(field, 'Field');
    if (!Buffer.isBuffer(value) || value.length > maxFieldBytes) invalid('One encoded storage field cannot exceed 1 MiB.');
    size += 7 + Buffer.byteLength(account) + Buffer.byteLength(category) + Buffer.byteLength(field);
    const position = size;
    size += value.length;
    if (size - headerLength - 18 > maxFrameBytes) invalid('A batch cannot exceed 2 MiB.');
    validateValue(value);
    return { account, category, field, value, position };
  });
  const bytes = Buffer.allocUnsafe(size);
  transactionStart.copy(bytes);
  bytes.writeUInt32LE(size, 4);
  bytes.writeUInt32LE(crc32(bytes.subarray(0, 8)), 8);
  let offset = bytes.writeUInt16LE(fields.length, headerLength + 16);
  for (const { account, category, field, value } of fields) {
    for (const name of [account, category, field]) {
      const length = bytes.write(name, offset + 1);
      bytes[offset] = length;
      offset += length + 1;
    }
    offset = bytes.writeUInt32LE(value.length, offset);
    offset += value.copy(bytes, offset);
  }
  return { bytes, fields };
}

export function seal(record: Prepared, sequence: number, time: number, offset: number): RecordData {
  const { bytes, fields } = record;
  bytes.writeBigUInt64LE(BigInt(sequence), headerLength);
  bytes.writeBigUInt64LE(BigInt(time), headerLength + 8);
  bytes.writeUInt32LE(crc32(bytes.subarray(headerLength)), 12);
  for (const field of fields) field.position += offset;
  return { sequence, time, fields };
}

function decode(bytes: Buffer, start: number): RecordData {
  check(crc32(bytes.subarray(headerLength)) === bytes.readUInt32LE(12));
  const sequence = Number(bytes.readBigUInt64LE(headerLength));
  const time = Number(bytes.readBigUInt64LE(headerLength + 8));
  check(Number.isSafeInteger(sequence) && sequence > 0 && Number.isSafeInteger(time) && time > 0 && time <= 8640000000000000);
  const count = bytes.readUInt16LE(headerLength + 16);
  check(count > 0 && count <= maxBatchFields);
  let offset = headerLength + 18;
  const name = (): string => {
    const length = bytes.readUInt8(offset++);
    const data = bytes.subarray(offset, offset + length);
    check(data.length === length && isUtf8(data));
    offset += length;
    return identifier(data.toString('utf8'), 'Storage name');
  };
  const fields: Field[] = [];
  for (let index = 0; index < count; ++index) {
    const account = name(), category = name(), field = name();
    const length = bytes.readUInt32LE(offset);
    offset += 4;
    check(length <= maxFieldBytes && offset + length <= bytes.length);
    const value = bytes.subarray(offset, offset + length);
    validateValue(value);
    fields.push({ account, category, field, value, position: start + offset });
    offset += length;
  }
  check(offset === bytes.length);
  validateTargets(fields);
  return { sequence, time, fields };
}

// Scan bounded blocks. Only the active WAL may have an incomplete final frame.
export async function scan(directory: string, name: string, expectedBytes: number | undefined,
  visit: (record: RecordData) => void, flush?: () => Promise<void>): Promise<number> {
  const path = join(directory, name);
  const file = await disk(() => open(path, expectedBytes === undefined ? 'r+' : 'r'));
  try {
    const size = (await disk(() => file.stat())).size;
    if (expectedBytes !== undefined) check(expectedBytes === size);
    const header = fileHeader(name);
    check((await disk(() => readExactly(file, 0, header.length))).equals(header));
    let start = header.length;
    let remaining: Buffer = Buffer.alloc(0);
    let length = 0;
    while (start + remaining.length < size) {
      const offset = start + remaining.length;
      const block = await disk(() => readExactly(file, offset, Math.min(256 * 1024, size - offset)));
      const buffer = remaining.length ? Buffer.concat([remaining, block]) : block;
      let pos = 0;
      while (buffer.length - pos >= headerLength) {
        check(buffer.subarray(pos, pos + 4).equals(transactionStart));
        length = buffer.readUInt32LE(pos + 4);
        check(length > headerLength + 18 && length <= maxRecordBytes && buffer.readUInt32LE(pos + 8) === crc32(buffer.subarray(pos, pos + 8)));
        if (buffer.length - pos < length) break;
        visit(decode(buffer.subarray(pos, pos + length), start + pos));
        pos += length;
      }
      start += pos;
      remaining = buffer.subarray(pos);
      if (flush) await flush();
    }
    if (remaining.length) {
      check(expectedBytes === undefined && remaining.subarray(0, 4).equals(transactionStart.subarray(0, remaining.length)));
      if (remaining.length >= 8) {
        const bytes = remaining.readUInt32LE(4);
        check(bytes > headerLength + 18 && bytes <= maxRecordBytes);
      }
      if (remaining.length >= 12) check(remaining.readUInt32LE(8) === crc32(remaining.subarray(0, 8)));
      await disk(async () => {
        await writeFile(join(directory, 'tail-' + uniqueName()), remaining, { flag: 'wx', mode: 0o600, flush: true });
        await syncDirectory(directory);
        await file.truncate(start);
        await file.sync();
      });
    }
    return start;
  } finally { await disk(() => file.close()); }
}
