import { Reader, tag } from './binary.ts';
import { CryptoService } from './crypto-service.ts';
import { array, boolean, countValue, nil, record, string, textValue } from './host-values.ts';
import { identifier } from './identity.ts';
import { invalid } from './wire.ts';
import type { Invocation } from './net-protocol.ts';
import { maxBatchFields } from './storage.ts';
import type { Storage, StorageChange } from './storage.ts';

function batchChanges(data: Buffer): StorageChange[] {
  const reader = new Reader(data);
  if (reader.u32() !== 1 || reader.u8() !== tag.table) invalid('WriteBatch requires one array of changes.');
  const count = reader.count(2);
  if (!count || count > maxBatchFields) invalid('WriteBatch requires 1–256 field changes.');
  const changes = new Array<StorageChange>(count);
  for (let i = 0; i < count; ++i) {
    const index = Number(countValue(reader.value(), 0n, BigInt(count), 'Index')) - 1;
    if (index < 0 || changes[index] || reader.u8() !== tag.table) invalid('Expected a dense list of field changes.');
    const size = reader.count(2);
    if (size < 3 || size > 4) invalid('Invalid field change.');
    const fields = new Map<string, Buffer>();
    for (let j = 0; j < size; ++j) {
      const key = textValue(reader.value());
      if (!['account', 'category', 'field', 'value'].includes(key) || fields.has(key)) invalid('Invalid change property.');
      fields.set(key, reader.value());
    }
    changes[index] = {
      account: textValue(fields.get('account') ?? nil, 'Account'),
      category: textValue(fields.get('category') ?? nil, 'Category'),
      field: textValue(fields.get('field') ?? nil, 'Field'),
      value: fields.get('value') ?? nil
    };
  }
  reader.end();
  return changes;
}

export class LuaServices {
  private readonly storage: Storage;
  readonly crypto = new CryptoService();

  constructor(storage: Storage) { this.storage = storage; }

  async batch(project: string, data: Buffer, signal: AbortSignal): Promise<Buffer> {
    await this.storage.writeBatch(project, batchChanges(data), signal);
    return nil;
  }

  async call(project: string, invocation: Invocation, name: string, args: Buffer[], signal: AbortSignal): Promise<Buffer> {
    const argument = (index: number): Buffer => args[index - 1] ?? nil;
    const named = (index: number, label: string): string => identifier(textValue(argument(index), label), label);
    const optional = (index: number, label: string): string | undefined => argument(index)[0] === tag.nil ? undefined : named(index, label);
    const limit = (index: number): number => {
      const value = Number(countValue(argument(index), 50n, 100n, 'Limit'));
      if (!value) invalid('Limit must be from 1 through 100.');
      return value;
    };
    if (name === 'AccountExists') return boolean(await this.storage.accountExists(project, named(1, 'Account'), signal));
    if (name === 'ListAccounts') {
      const count = countValue(argument(1), 0n, 9_223_372_036_854_775_807n, 'sampleCount');
      const accounts = await this.storage.listAccounts(project, optional(2, 'Category'), count, signal);
      return array(accounts.map(string));
    }
    if (name === 'ListAccountsPage') {
      const result = await this.storage.pageAccounts(project, {
        category: optional(1, 'Category'), after: optional(2, 'Cursor'), limit: limit(3), signal
      });
      return record({ accounts: array(result.names.map(string)), nextCursor: result.nextCursor ? string(result.nextCursor) : undefined });
    }
    if (name === 'ReadField') {
      const result = await this.storage.readField(project, named(1, 'Account'), named(2, 'Category'), named(3, 'Field'), signal);
      return record({ found: boolean(result.found), value: result.value });
    }
    if (name === 'ListFields') {
      const result = await this.storage.listFields(project, named(1, 'Account'), named(2, 'Category'), optional(3, 'Cursor'), limit(4), signal);
      return record({
        entries: array(result.entries.map(entry => record({ key: string(entry.key), value: entry.value }))),
        nextCursor: result.nextCursor ? string(result.nextCursor) : undefined
      });
    }
    if (name === 'WriteField' && invocation.request.type !== 'snapshot') {
      await this.storage.writeField(project, named(1, 'Account'), named(2, 'Category'), named(3, 'Field'), argument(4), signal);
      return nil;
    }
    return invalid('Invalid storage operation.');
  }
}
