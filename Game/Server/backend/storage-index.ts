import { randomInt } from 'node:crypto';
import { crc32 } from 'node:zlib';
import { tag } from './binary.ts';
import { invalid, maxNodes } from './wire.ts';
import type { PageOptions } from './storage.ts';

export interface Location {
  file: string;
  offset: number;
  length: number;
  sequence: number;
  crc: number;
}

export interface Field {
  account: string;
  category: string;
  field: string;
  value: Buffer;
  position: number;
}

export interface RecordData { sequence: number; time: number; fields: Field[] }

function less(left: string, right: string): boolean {
  // For well-formed strings, code point order is the same as UTF-8 byte order.
  for (let i = 0; i < Math.min(left.length, right.length); ++i) {
    if (left.charCodeAt(i) !== right.charCodeAt(i)) return left.codePointAt(i)! < right.codePointAt(i)!;
  }
  return left.length < right.length;
}

function lowerBound<T>(items: T[], before: (item: T) => boolean): number {
  let lo = 0, hi = items.length;
  while (lo < hi) {
    const mid = (lo + hi) >>> 1;
    if (before(items[mid])) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}

// Sorted leaves keep insertions local. Neither seeking a cursor nor reading
// one page requires sorting or copying the rest of a category.
class Names {
  private readonly leaves: string[][] = [];
  size = 0;

  private seek(key: string): number {
    return lowerBound(this.leaves, leaf => less(leaf[leaf.length - 1], key));
  }

  add(key: string): void {
    ++this.size;
    if (!this.leaves.length) { this.leaves.push([key]); return; }
    const index = Math.min(this.seek(key), this.leaves.length - 1);
    const leaf = this.leaves[index];
    leaf.splice(lowerBound(leaf, item => less(item, key)), 0, key);
    if (leaf.length > 512) this.leaves.splice(index + 1, 0, leaf.splice(256));
  }

  delete(key: string): void {
    const index = this.seek(key);
    const leaf = this.leaves[index];
    leaf.splice(lowerBound(leaf, item => less(item, key)), 1);
    if (!leaf.length) this.leaves.splice(index, 1);
    --this.size;
  }

  *iterate(after?: string, descending = false): IterableIterator<string> {
    let index = after === undefined ? (descending ? this.leaves.length - 1 : 0) : this.seek(after);
    if (descending && index === this.leaves.length) --index;
    for (; index >= 0 && index < this.leaves.length; index += descending ? -1 : 1) {
      const leaf = this.leaves[index];
      if (descending) {
        const end = after === undefined ? leaf.length : lowerBound(leaf, name => less(name, after!));
        for (let i = end - 1; i >= 0; --i) yield leaf[i];
      } else {
        const start = after === undefined ? 0 : lowerBound(leaf, name => !less(after!, name));
        for (let i = start; i < leaf.length; ++i) yield leaf[i];
      }
      after = undefined;
    }
  }

  page(options: PageOptions, descending = false): { names: string[]; nextCursor: string | null } {
    const limit = options.limit ?? 50;
    if (!Number.isSafeInteger(limit) || limit < 1 || limit > 100) invalid('Page size must be 1–100.');
    const query = options.query?.toLowerCase();
    const names: string[] = [];
    for (const name of this.iterate(options.after, descending)) {
      if (query && !name.toLowerCase().includes(query)) continue;
      if (names.length === limit) return { names, nextCursor: names[limit - 1] };
      names.push(name);
    }
    return { names, nextCursor: null };
  }

  sample(amount: bigint): string[] {
    const n = amount === 0n ? this.size : Math.min(this.size, Number(amount));
    if (n * 2 + 1 > maxNodes) invalid('Too many accounts. Request a smaller sample.');
    if (amount === 0n) return Array.from(this.iterate());
    const offsets: number[] = [];
    let length = 0;
    for (const leaf of this.leaves) offsets.push(length += leaf.length);
    const swaps = new Map<number, number>();
    const result: string[] = [];
    for (let i = 0; i < n; ++i) {
      const pick = randomInt(i, length);
      const index = swaps.get(pick) ?? pick;
      swaps.set(pick, swaps.get(i) ?? i);
      const leaf = lowerBound(offsets, end => end <= index);
      result.push(this.leaves[leaf][index - (offsets[leaf - 1] ?? 0)]);
    }
    return result;
  }
}

export interface Category {
  fields: Map<string, Location>;
  names: Names;
  size: number;
  updated: number;
  sequence: number;
  marker?: Location;
}

interface Account { categories: Map<string, Category>; names: Names }

export class StorageIndex {
  readonly accounts = new Map<string, Account>();
  readonly names = new Names();
  readonly categories = new Names();
  private readonly byCategory = new Map<string, Names>();
  private readonly empty = new Names();
  private frozen?: { sequence: number; previous: Map<string, Location> };
  fieldCount = 0;

  accountsFor(category?: string): Names {
    return category === undefined ? this.names : this.byCategory.get(category) ?? this.empty;
  }

  categoriesFor(account: string): Names { return this.accounts.get(account)?.names ?? this.empty; }

  get(account: string, category: string): Category | undefined {
    return this.accounts.get(account)?.categories.get(category);
  }

  private ensure(accountId: string, categoryId: string): Category {
    let account = this.accounts.get(accountId);
    if (!account) {
      account = { categories: new Map(), names: new Names() };
      this.accounts.set(accountId, account);
      this.names.add(accountId);
    }
    let category = account.categories.get(categoryId);
    if (!category) {
      category = { names: new Names(), fields: new Map(), size: 0, updated: 0, sequence: 0 };
      account.categories.set(categoryId, category);
      account.names.add(categoryId);
      let members = this.byCategory.get(categoryId);
      if (!members) {
        members = new Names();
        this.categories.add(categoryId);
        this.byCategory.set(categoryId, members);
      }
      members.add(accountId);
    }
    return category;
  }

  freeze(sequence: number): void { this.frozen = { sequence, previous: new Map() }; }
  thaw(): void { this.frozen = undefined; }

  // Preserve only overwritten locations while a compactor walks immutable files.
  private retire(location: Location): void {
    if (this.frozen && location.sequence <= this.frozen.sequence) {
      this.frozen.previous.set(location.file + ':' + location.offset, location);
    }
  }

  atCheckpoint(file: string, item: Field): Location | undefined {
    const category = this.get(item.account, item.category)!;
    const live = item.value[0] === tag.nil ? category.marker : category.fields.get(item.field);
    if (live && live.file === file && live.offset === item.position) return live;
    return this.frozen!.previous.get(file + ':' + item.position);
  }

  apply(file: string, record: RecordData, replace?: (previous: Location, next: Location, value: Buffer) => void): void {
    for (const { account, category, field, value, position } of record.fields) {
      const group = this.ensure(account, category);
      const location: Location = { file, offset: position, length: value.length, crc: crc32(value), sequence: record.sequence };
      const previous = group.fields.get(field);
      if (previous) {
        this.retire(previous);
        replace?.(previous, location, value);
        group.size -= previous.length;
      }
      if (value[0] === tag.nil) {
        if (previous) { --this.fieldCount; group.names.delete(field); group.fields.delete(field); }
      } else {
        if (!previous) { ++this.fieldCount; group.names.add(field); }
        group.size += value.length;
        group.fields.set(field, location);
      }
      if (record.sequence >= group.sequence) {
        if (group.marker) this.retire(group.marker);
        // Keep a deletion if it carries the category's most recent timestamp,
        // even when no fields remain.
        group.marker = value[0] === tag.nil ? location : undefined;
        group.sequence = record.sequence;
        group.updated = record.time;
      }
    }
  }
}
