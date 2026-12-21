import { ApiError } from './errors.ts';
import { maxNameBytes } from './net-protocol.generated.ts';

export { maxFrameBytes, maxDepth, maxNodes } from './net-protocol.generated.ts';

export type WireValue = ['nil'] | ['bool', boolean] | ['int', string] | ['float', string] | ['string', string] | ['table', [WireValue, WireValue][]];

export function invalid(message: string): never { throw new ApiError(400, 'InvalidArgument', message); }

export function networkName(value: unknown, label: string): string {
  if (typeof value !== 'string' || value.length > maxNameBytes || !/^[A-Za-z0-9._-]+$/.test(value)) {
    return invalid(`${label} must contain 1-${maxNameBytes} ASCII letters, digits, dots, underscores or hyphens.`);
  }
  return value;
}

export function stringValue(value: string): WireValue { return ['string', Buffer.from(value, 'utf8').toString('base64')]; }
