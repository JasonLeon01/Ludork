import { Reader, tag, Writer } from './binary.ts';
import { invalid, maxNodes } from './wire.ts';

export const nil = Buffer.from([tag.nil]);
export function boolean(value: boolean): Buffer { return Buffer.from([value ? tag.yes : tag.no]); }
export function bytes(value: Buffer): Buffer { return new Writer().scalar(value).end(); }
export function string(value: string): Buffer { return new Writer().scalar(value).end(); }

export function array(values: Buffer[]): Buffer {
  if (values.length * 2 + 1 > maxNodes) invalid('Too many elements. Request a smaller page.');
  const writer = new Writer().u8(tag.table).u32(values.length);
  for (const [index, value] of values.entries()) writer.scalar(BigInt(index + 1)).raw(value);
  return writer.end();
}

export function record(fields: Record<string, Buffer | undefined>): Buffer {
  const writer = new Writer();
  const start = writer.beginTable();
  let count = 0;
  for (const [name, value] of Object.entries(fields)) {
    if (!value || value[0] === tag.nil) continue;
    writer.scalar(name).raw(value);
    ++count;
  }
  writer.endTable(start, count);
  return writer.end();
}

function payload(value: Buffer, expected: number, message: string): Reader {
  const reader = new Reader(value);
  if (reader.u8() !== expected) invalid(message);
  return reader;
}

export function textValue(value: Buffer, label = 'Argument'): string {
  return payload(value, tag.bytes, label + ' must be a string.').text();
}

export function byteValue(value: Buffer, limit: number): Buffer {
  const message = 'Invalid byte string or length.';
  const data = payload(value, tag.bytes, message).bytes();
  if (data.length > limit) invalid(message);
  return data;
}

export function countValue(value: Buffer, fallback: bigint, maximum: bigint, label: string): bigint {
  if (value[0] === tag.nil) return fallback;
  const count = payload(value, tag.int, label + ' must be an integer.').i64();
  if (count < 0n || count > maximum) invalid(label + ' is outside the supported range.');
  return count;
}

export function readArguments(data: Buffer): Buffer[] {
  const reader = new Reader(data);
  const count = reader.count(1);
  if (count > 8) invalid('Too many host arguments.');
  const values = Array.from({ length: count }, () => reader.value());
  reader.end();
  return values;
}

export function strings(data: Buffer, max: number): string[] {
  const reader = new Reader(data);
  if (reader.u8() !== tag.table) invalid('Expected a list.');
  const size = reader.count(2);
  if (!size || size > max) invalid('Invalid list size.');
  const names = new Array<string>(size);
  for (let i = 0; i < size; ++i) {
    const index = Number(countValue(reader.value(), 0n, BigInt(size), 'Index'));
    if (!index || names[index - 1] !== undefined) invalid('Expected a dense list.');
    names[index - 1] = textValue(reader.value());
  }
  reader.end();
  return names;
}
