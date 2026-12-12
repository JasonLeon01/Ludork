import { createHash, randomUUID } from 'node:crypto';
import { lstat, mkdir, open, readFile, readdir, rename, rm, rmdir, unlink, writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { ApiError, systemCode } from './errors.ts';
import { decodeName } from './identity.ts';
import { disk, mapFiles } from './storage-io.ts';
import type { StorageLocks } from './storage-locks.ts';

export const maxBatchFiles = 64;
export const maxDataBytes = 1024 * 1024;
const journalName = /^\.batch-[a-f0-9]{8}-(?:[a-f0-9]{4}-){3}[a-f0-9]{12}$/;
const durable = { flag: 'wx', mode: 0o600, flush: true };
interface Entry { path: string; hash: string }

function hash(data: string | Buffer): string { return createHash('sha256').update(data).digest('hex'); }

async function syncDirectory(path: string): Promise<void> {
  // Node does not expose directory handles for fsync on Windows. Individual files are flushed on all platforms.
  if (process.platform === 'win32') return;
  const handle = await open(path, 'r');
  try { await handle.sync(); }
  finally { await handle.close(); }
}

async function ensureDirectory(path: string): Promise<void> {
  if (await mkdir(path, { recursive: true, mode: 0o700 })) await syncDirectory(dirname(path));
  else if (!(await lstat(path)).isDirectory()) throw new Error('Invalid storage directory.');
}

async function checkedFile(path: string, limit: number): Promise<Buffer> {
  const info = await lstat(path);
  if (!info.isFile() || info.size > limit) throw new Error('Invalid transaction file.');
  return readFile(path);
}

function parseEntries(bytes: Buffer): Entry[] {
  const entries: unknown = JSON.parse(bytes.toString('utf8'));
  if (!Array.isArray(entries) || !entries.length || entries.length > maxBatchFiles) throw new Error('Invalid transaction journal.');
  let previous = '';
  for (const entry of entries) {
    const parts = typeof entry?.path === 'string' && /^([a-f0-9]+)\/([a-f0-9]+)\.ldata$/.exec(entry.path);
    if (!parts || !decodeName(parts[1]) || !decodeName(parts[2]) || entry.path <= previous ||
        typeof entry.hash !== 'string' || !/^[a-f0-9]{64}$/.test(entry.hash)) throw new Error('Invalid transaction entry.');
    previous = entry.path;
  }
  return entries;
}

async function apply(project: string, journal: string, entries: Entry[], recovering: boolean): Promise<void> {
  const directories = [...new Set(entries.map(entry => dirname(join(project, entry.path))))];
  await mapFiles(directories, path => disk(() => ensureDirectory(path)));
  for (const [index, entry] of entries.entries()) {
    const source = join(journal, String(index));
    const destination = join(project, entry.path);
    await disk(async () => {
      if (recovering) {
        // An earlier rename may have completed even if the process never observed its return.
        let bytes: Buffer;
        try { bytes = await checkedFile(source, maxDataBytes); }
        catch (error) {
          if (systemCode(error) !== 'ENOENT') throw error;
          if (hash(await checkedFile(destination, maxDataBytes)) !== entry.hash) throw new Error('Missing committed data.', { cause: error });
          return;
        }
        if (hash(bytes) !== entry.hash) throw new Error('Damaged committed data.');
      }
      await rename(source, destination);
    });
  }
  await mapFiles(directories, path => disk(() => syncDirectory(path)));
  await disk(async () => {
    await unlink(join(journal, 'committed.json'));
    await syncDirectory(journal);
    await rmdir(journal);
    await syncDirectory(project);
  });
}

export async function recoverBatches(project: string): Promise<void> {
  const directories = await disk(async () => {
    try {
      if (!(await lstat(project)).isDirectory()) throw new Error('Invalid project data directory.');
      return (await readdir(project)).filter(name => journalName.test(name)).sort();
    } catch (error) { if (systemCode(error) === 'ENOENT') return []; throw error; }
  });
  for (const name of directories) {
    const journal = join(project, name);
    const entries = await disk(async () => {
      if (!(await lstat(journal)).isDirectory()) throw new Error('Invalid transaction directory.');
      try { return parseEntries(await checkedFile(join(journal, 'committed.json'), 32 * 1024)); }
      catch (error) {
        if (systemCode(error) !== 'ENOENT') throw error;
        await rm(journal, { recursive: true, force: true });
        return null;
      }
    });
    if (entries) await apply(project, journal, entries, true);
  }
}

export async function commitBatch(project: string, locks: StorageLocks, paths: string[], prepare: (path: string) => Promise<string>,
  invalidate: () => void, signal?: AbortSignal): Promise<void> {
  const journal = join(project, `.batch-${randomUUID()}`);
  let created = false;
  let committed = false;
  try {
    const device = await disk(async () => {
      signal?.throwIfAborted();
      await ensureDirectory(project);
      await mkdir(journal, { mode: 0o700 });
      created = true;
      return (await lstat(journal)).dev;
    });
    // A link or mount here could make atomic replacement impossible after the commit point.
    const accounts = [...new Set(paths.map(path => dirname(join(project, path))))];
    await mapFiles(accounts, directory => disk(async () => {
      try {
        const target = await lstat(directory);
        if (!target.isDirectory() || target.dev !== device) throw new Error('Invalid batch destination.');
      } catch (error) { if (systemCode(error) !== 'ENOENT') throw error; }
    }));
    const entries = await mapFiles(paths, async (path, index) => {
      signal?.throwIfAborted();
      const data = await prepare(path);
      await disk(() => writeFile(join(journal, String(index)), data, durable));
      return { path, hash: hash(data) };
    });
    await disk(async () => {
      await writeFile(join(journal, 'prepared.json'), JSON.stringify(entries), durable);
      await syncDirectory(journal);
      await syncDirectory(project);
    });
    await locks.publish(async () => {
      try {
        await disk(async () => {
          signal?.throwIfAborted();
          await rename(join(journal, 'prepared.json'), join(journal, 'committed.json'));
          committed = true;
          await syncDirectory(journal);
        });
        await apply(project, journal, entries, false);
        invalidate();
      } catch (error) {
        if (committed) locks.failClosed();
        throw error;
      }
    });
  } catch (error) {
    if (created && !committed) await disk(() => rm(journal, { recursive: true, force: true })).catch(() => undefined);
    if (error instanceof ApiError || signal?.reason === error) throw error;
    throw new ApiError(500, 'StorageFailure', committed ? 'The committed batch requires recovery.' : 'The batch could not be prepared.');
  }
}
