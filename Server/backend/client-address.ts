import { BlockList, isIP, SocketAddress } from 'node:net';
import { invalid } from './wire.ts';

function addressOf(address: string): string {
  const family = isIP(address);
  if (family === 0 || address.includes('%')) invalid('Invalid client address.');
  if (family === 4) return address;
  const canonical = new SocketAddress({ address, family: 'ipv6' }).address;
  return canonical.startsWith('::ffff:') ? canonical.slice(7) : canonical;
}

export function proxyAddresses(entries: string[]): BlockList {
  const block = new BlockList();
  for (const entry of entries) {
    const [address, bits, extra] = entry.split('/');
    const ip = addressOf(address);
    const family = isIP(ip) === 4 ? 'ipv4' : 'ipv6';
    if (bits === undefined) block.addAddress(ip, family);
    else {
      if (extra !== undefined || !/^(0|[1-9][0-9]{0,2})$/.test(bits) || isIP(ip) !== isIP(address)) invalid('Invalid trusted proxy subnet.');
      block.addSubnet(ip, Number(bits), family);
    }
  }
  return block;
}

export function trustedProxies(value: unknown): string[] {
  if (value === undefined) return [];
  if (!Array.isArray(value) || value.length > 256 || value.some(item => typeof item !== 'string')) {
    throw new Error('trustedProxies must list up to 256 IP addresses or CIDR ranges.');
  }
  proxyAddresses(value);
  return value;
}

export function clientAddress(peer: string, forwarded: string | undefined, trusted: BlockList): string {
  let address = addressOf(peer);
  if (!forwarded || !trusted.check(address, isIP(address) === 4 ? 'ipv4' : 'ipv6')) return address;
  const chain = forwarded.split(',');
  if (chain.length > 32) invalid('Too many proxy hops.');
  for (let i = chain.length - 1; i >= 0; --i) {
    address = addressOf(chain[i].trim());
    if (!trusted.check(address, isIP(address) === 4 ? 'ipv4' : 'ipv6')) break;
  }
  return address;
}
