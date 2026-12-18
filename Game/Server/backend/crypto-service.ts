import { createHmac, randomBytes, scrypt, timingSafeEqual } from 'node:crypto';
import { AccessLimits } from './access-limits.ts';
import { ApiError } from './errors.ts';
import { boolean, byteValue, bytes, countValue, nil, string, textValue } from './host-values.ts';
import { encodeName } from './identity.ts';
import { invalid } from './wire.ts';

const options = { N: 32768, r: 8, p: 3, maxmem: 64 * 1024 * 1024 };
const format = /^scrypt\$32768\$8\$3\$([0-9a-f]{32})\$([0-9a-f]{64})$/;

export class CryptoService {
  private readonly attempts = new AccessLimits(5, 10000);
  private active = 0;

  async execute(project: string, address: string | undefined, name: string, args: Buffer[]): Promise<Buffer> {
    const first = args[0] ?? nil, second = args[1] ?? nil;
    if (name === 'RandomBytes') {
      const length = Number(countValue(first, 0n, 4096n, 'Length'));
      if (!length) invalid('A positive byte count is required.');
      return bytes(randomBytes(length));
    }
    if (name === 'TimingSafeEqual') {
      const a = byteValue(first, 4096), b = byteValue(second, 4096);
      return boolean(a.length === b.length && timingSafeEqual(a, b));
    }
    if (name === 'HmacSha256') {
      const keyName = textValue(first);
      if (!/^[A-Z][A-Z0-9_]{0,63}$/.test(keyName)) invalid('Invalid HMAC key name.');
      const secret = process.env['LUDORK_SERVER_HMAC_' + encodeName(project).toUpperCase() + '_' + keyName];
      if (!secret || !/^(?:[0-9a-fA-F]{2}){32,64}$/.test(secret)) throw new ApiError(500, 'ServerFailure', 'HMAC key unavailable.');
      return bytes(createHmac('sha256', Buffer.from(secret, 'hex')).update(byteValue(second, 65536)).digest());
    }
    if (name !== 'PasswordHash' && name !== 'PasswordVerify') invalid('Unknown cryptographic operation.');
    const password = byteValue(first, 4096);
    if (!password.length) invalid('A password is required.');
    const match = name === 'PasswordVerify' ? format.exec(textValue(second)) : null;
    if (name === 'PasswordVerify' && !match) return boolean(false);
    if (this.active >= 2) throw new ApiError(429, 'RateLimited', 'Password service busy.', 1);
    this.attempts.admit(project + '\0' + (address ?? 'internal'));
    const salt = match ? Buffer.from(match[1], 'hex') : randomBytes(16);
    ++this.active;
    try {
      const hash = await new Promise<Buffer>((resolve, reject) => {
        scrypt(password, salt, 32, options, (error, result) => error ? reject(error) : resolve(result));
      });
      if (match) return boolean(timingSafeEqual(hash, Buffer.from(match[2], 'hex')));
      return string(['scrypt', options.N, options.r, options.p, salt.toString('hex'), hash.toString('hex')].join('$'));
    } finally { --this.active; }
  }
}
