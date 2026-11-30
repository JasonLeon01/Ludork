export const DOCS_CONTENT_ROOT: 'documents'
export function isReleaseVersion(value: unknown): value is string
export function getDocsContentDir(version: string): string
export function getDocsRoute(version: string): string
export function sortDocsVersions(versions: unknown): string[]
