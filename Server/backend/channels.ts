import { ApiError } from './errors.ts';
import type { NetEvent } from './net-protocol.ts';

interface Member { id: string; channels: Set<string> }
interface Delivery { frame: Buffer; members: Member[]; cursor: number }

function full(): never { throw new ApiError(429, 'RateLimited', 'The channel delivery budget is full.', 1); }

export class Channels {
  private readonly members = new Map<string, Member>();
  private readonly channels = new Map<string, Set<Member>>();
  private readonly send: (id: string, frame: Buffer) => void;
  private readonly deliveries = new Set<Delivery>();
  private bytes = 0;
  private count = 0;
  private flushing = false;
  get size(): number { return this.channels.size; }
  get online(): number { return this.members.size; }
  ids(): IterableIterator<string> { return this.members.keys(); }
  has(id: string): boolean { return this.members.has(id); }

  constructor(send: (id: string, frame: Buffer) => void) { this.send = send; }

  add(id: string): void { this.members.set(id, { id, channels: new Set() }); }

  remove(id: string): void {
    const member = this.members.get(id);
    if (!member) return;
    for (const name of member.channels) this.update(member, name, false);
    this.members.delete(id);
  }

  clear(): void {
    this.deliveries.clear(); this.members.clear(); this.channels.clear();
    this.bytes = 0; this.count = 0;
  }

  private update(member: Member, name: string, join: boolean): void {
    if (join) {
      if (member.channels.size >= 256) full();
      const group = this.channels.get(name) ?? new Set<Member>();
      group.add(member);
      this.channels.set(name, group);
      member.channels.add(name);
    } else {
      const group = this.channels.get(name)!;
      group.delete(member);
      if (!group.size) this.channels.delete(name);
      member.channels.delete(name);
    }
  }

  // Resolve membership at commit. An unbound/rebound session has a new Member identity.
  commit(events: NetEvent[], acknowledge?: () => void): void {
    const changes: (() => void)[] = [];
    const batch: Delivery[] = [];
    let count = this.count, bytes = this.bytes;
    let visited = 0;
    try {
      for (const { kind, targets, frame } of events) {
        if (kind === 'join' || kind === 'leave') {
          const [name, id] = targets;
          const member = this.members.get(id);
          const join = kind === 'join';
          if (member && member.channels.has(name) !== join) {
            this.update(member, name, join);
            changes.push(() => this.update(member, name, !join));
          }
          continue;
        }
        const selected = new Set<Member>();
        const select = (member: Member): void => {
          if (++visited > 262144) full();
          if (selected.has(member)) return;
          if (++count > 65536 || (bytes += frame!.length) > 64 * 1024 * 1024) full();
          selected.add(member);
        };
        if (kind === 'broadcast') {
          for (const member of this.members.values()) select(member);
        } else if (kind === 'publish') {
          for (const channel of new Set(targets)) this.channels.get(channel)?.forEach(select);
        } else {
          for (const id of targets) {
            const member = this.members.get(id);
            if (member) select(member);
          }
        }
        if (selected.size) batch.push({ frame: frame!, members: Array.from(selected), cursor: 0 });
      }
      acknowledge?.();
    } catch (error) {
      for (const undo of changes.reverse()) undo();
      throw error;
    }
    this.count = count; this.bytes = bytes;
    for (const delivery of batch) this.deliveries.add(delivery);
    if (batch.length && !this.flushing) this.flush();
  }

  private flush(): void {
    this.flushing = true;
    let budget = 256;
    for (const delivery of this.deliveries) {
      while (delivery.cursor < delivery.members.length) {
        if (!budget--) { setImmediate(() => this.flush()); return; }
        const member = delivery.members[delivery.cursor++];
        this.bytes -= delivery.frame.length;
        --this.count;
        if (this.members.get(member.id) === member) this.send(member.id, delivery.frame);
      }
      this.deliveries.delete(delivery);
    }
    this.flushing = false;
  }
}
