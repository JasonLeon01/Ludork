import { join } from 'node:path';
import { parentPort, workerData } from 'node:worker_threads';
import { ApiError } from './errors.ts';
import { encodeName } from './identity.ts';
import type { StorageRequest } from './storage.ts';
import { inspectCategory, listFields, search } from './storage-inspector.ts';
import { mapFiles } from './storage-io.ts';
import { StorageProject } from './storage-project.ts';

const projects = new Map<string, StorageProject>();
const active = new Map<number, AbortController>();
const { root, cacheMiB }: { root: string; cacheMiB: Record<string, number> } = workerData;

async function run(request: StorageRequest, signal: AbortSignal): Promise<unknown> {
  if (request.op === 'recover') {
    await mapFiles(request.projects, async name => {
      const project = new StorageProject(join(root, encodeName(name)), Object.hasOwn(cacheMiB, name) ? cacheMiB[name] : 64);
      projects.set(name, project);
      try { await project.recover(); }
      catch (error) {
        throw new ApiError(500, 'StorageFailure', `Cannot open storage for ${name}. Keep the existing files intact. ${error instanceof Error ? error.message : ''}`);
      }
    });
    return;
  }
  if (request.op === 'close') {
    await Promise.all([...projects.values()].map(project => project.close()));
    return;
  }
  const project = projects.get(request.project);
  if (!project) throw new ApiError(500, 'StorageFailure', 'Unknown storage project.');
  const index = project.index;
  switch (request.op) {
    case 'summary': return project.summary();
    case 'accountExists': return index.accounts.has(request.account);
    case 'listAccounts': return index.accountsFor(request.category).sample(request.sampleCount);
    case 'pageAccounts': return index.accountsFor(request.options.category).page(request.options, request.options.descending);
    case 'categories': return index.categoriesFor(request.account).page(request.options);
    case 'readField': {
      const entry = index.get(request.account, request.category)?.fields.get(request.field);
      return entry ? project.read(() => project.load(entry)) : null;
    }
    case 'listFields': return project.read(() => listFields(project, request.account, request.category, request.before, request.limit));
    case 'readCategory': return project.read(() => inspectCategory(project, request.account, request.category, request.options));
    case 'search': return project.read(() => search(project, request.options));
    case 'write':
      for (const item of request.changes) item.value = Buffer.from(item.value.buffer, item.value.byteOffset, item.value.byteLength);
      return project.write(request.changes, signal);
  }
}

parentPort!.on('message', (message: { id: number; cancel: true } | { id: number; cancel?: false; request: StorageRequest }) => {
  const { id } = message;
  if (message.cancel) { active.get(id)?.abort(); return; }
  const controller = new AbortController();
  active.set(id, controller);
  void run(message.request, controller.signal)
    .then(data => parentPort!.postMessage({ id, data }))
    .catch((error: unknown) => {
      const failure = error instanceof ApiError ? error : new ApiError(500, 'StorageFailure', 'Storage operation failed.');
      parentPort!.postMessage({ id, error: { status: failure.status, code: failure.code, message: failure.message, retryAfterSeconds: failure.retryAfterSeconds } });
    })
    .finally(() => active.delete(id));
});
