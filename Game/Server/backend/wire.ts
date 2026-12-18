import { ApiError } from './errors.ts';

export type WireValue = ['nil'] | ['bool', boolean] | ['int', string] | ['float', string] | ['string', string] | ['table', [WireValue, WireValue][]];
export const maxFrameBytes = 2 * 1024 * 1024;
export const maxDepth = 64;
export const maxNodes = 65_536;

export function invalid(message: string): never { throw new ApiError(400, 'InvalidArgument', message); }

export function networkName(value: unknown, label: string): string {
  if (typeof value !== 'string' || !/^[A-Za-z0-9._-]{1,128}$/.test(value)) return invalid(`${label} must contain 1-128 ASCII letters, digits, dots, underscores or hyphens.`);
  return value;
}

export function stringValue(value: string): WireValue { return ['string', Buffer.from(value, 'utf8').toString('base64')]; }
