import { ipWriteIntervalSeconds } from './config.ts';
import type { ProjectConfig } from './config.ts';
import { identifier } from './identity.ts';
import { arrayValue, countValue, fieldValue, invalid, maxFrameBytes, maxNodes, recordValue, stringValue, textValue } from './wire.ts';
import type { WireValue } from './wire.ts';
import type { Invocation } from './net-protocol.ts';
import { maxBatchFields } from './storage.ts';
import type { Storage, StorageChange } from './storage.ts';
import type { WriteRateLimiter } from './write-rate-limiter.ts';

function batchChanges(args: WireValue): StorageChange[] {
  if (args[0] !== 'table' || args[1].length !== 1 || Buffer.byteLength(JSON.stringify(args)) > maxFrameBytes) {
    invalid('WriteBatch requires one array of changes within 2 MiB.');
  }
  const entries = fieldValue(args, 1);
  if (entries[0] !== 'table' || entries[1].length < 1 || entries[1].length > maxBatchFields) {
    invalid('WriteBatch requires 1–256 field changes.');
  }
  const changes = new Array<StorageChange>(entries[1].length);
  for (const [key, entry] of entries[1]) {
    const index = key[0] === 'int' ? Number(key[1]) - 1 : -1;
    if (index < 0 || index >= changes.length || changes[index]) invalid('Changes must form a dense array.');
    if (entry[0] !== 'table' || entry[1].length > 4 ||
        entry[1].some(([name]) => !['account', 'category', 'field', 'value'].includes(textValue(name, 'Change property')))) {
      invalid('A change must contain account, category, field and an optional value.');
    }
    changes[index] = {
      account: textValue(fieldValue(entry, 'account'), 'Account'),
      category: textValue(fieldValue(entry, 'category'), 'Category'),
      field: textValue(fieldValue(entry, 'field'), 'Field'),
      value: fieldValue(entry, 'value')
    };
  }
  return changes;
}

export class LuaServices {
  private readonly storage: Storage;
  private readonly limiter: WriteRateLimiter;
  constructor(storage: Storage, limiter: WriteRateLimiter) { this.storage = storage; this.limiter = limiter; }

  async call(project: string, config: ProjectConfig, invocation: Invocation, name: string, args: WireValue, signal?: AbortSignal): Promise<WireValue> {
    signal?.throwIfAborted();
    const argument = (index: number): WireValue => fieldValue(args, index);
    const named = (index: number, label: string): string => identifier(textValue(argument(index), label), label);
    const optionalName = (index: number, label: string): string | undefined => argument(index)[0] === 'nil' ? undefined : named(index, label);
    if (name === 'AccountExists') return ['bool', await this.storage.accountExists(project, named(1, 'Account'), signal)];
    if (name === 'ListAccounts') {
      const count = countValue(argument(1), 0n, 9_223_372_036_854_775_807n, 'sampleCount');
      const accounts = await this.storage.listAccounts(project, optionalName(2, 'Category'), count, signal);
      if (accounts.length * 2 + 1 > maxNodes) invalid('Too many accounts. Request a smaller sample.');
      const result = arrayValue(accounts.map(stringValue));
      if (Buffer.byteLength(JSON.stringify(result)) > maxFrameBytes) invalid('Too many accounts. Request a smaller sample.');
      return result;
    }
    if (name === 'ReadField') {
      const result = await this.storage.readField(project, named(1, 'Account'), named(2, 'Category'), named(3, 'Field'), signal);
      return recordValue({ found: ['bool', result.found], value: result.value });
    }
    if (name === 'ListFields') {
      const limit = Number(countValue(argument(4), 50n, 100n, 'limit'));
      if (limit < 1) invalid('limit must be from 1 through 100.');
      const result = await this.storage.listFields(project, named(1, 'Account'), named(2, 'Category'), optionalName(3, 'Cursor'), limit, signal);
      return recordValue({ entries: arrayValue(result.entries.map(entry => recordValue({ key: stringValue(entry.key), value: entry.value }))), nextCursor: result.nextCursor === null ? ['nil'] : stringValue(result.nextCursor) });
    }
    if (invocation.request.type === 'snapshot') invalid('Snapshot handlers cannot write data or consume a write interval.');
    if (name === 'AdmitWrite') {
      if (invocation.request.type !== 'rpc' || invocation.request.module !== 'Storage' || invocation.request.name !== 'WriteField') invalid('The configured write interval applies only to Storage.WriteField.');
      named(1, 'Account'); named(2, 'Category'); named(3, 'Field');
      this.limiter.admit(project, invocation.peer, ipWriteIntervalSeconds(config.ipWriteIntervalSeconds));
      return ['nil'];
    }
    if (name === 'WriteField') {
      await this.storage.writeField(project, named(1, 'Account'), named(2, 'Category'), named(3, 'Field'), argument(4), signal);
      return ['nil'];
    }
    if (name === 'WriteBatch') {
      await this.storage.writeBatch(project, batchChanges(args), signal);
      return ['nil'];
    }
    return invalid('The Lua host operation is not supported.');
  }
}
