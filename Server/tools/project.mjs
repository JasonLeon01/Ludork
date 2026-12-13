import { spawn, spawnSync } from 'node:child_process';
import { commonSource } from './common.mjs';
import { createHash } from 'node:crypto';
import { cp, lstat, mkdir, readFile, readdir, rm, writeFile } from 'node:fs/promises';
import { availableParallelism } from 'node:os';
import { basename, isAbsolute, join, relative } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('../', import.meta.url));
const built = join(root, 'dist', 'LudorkServer');
const [operation, argument, ...extra] = process.argv.slice(2);
const windows = process.platform === 'win32';
const cancellation = new AbortController();
const { signal } = cancellation;

function stop() {
  cancellation.abort();
  process.stdin.pause();
}

function run(command, args, onMessage, supervise = false) {
  signal.throwIfAborted();
  return new Promise((resolve, reject) => {
    const child = spawn(command, args, {
      cwd: root, windowsHide: true, detached: !windows,
      stdio: onMessage ? ['ignore', 2, 2, 'ipc'] : ['ignore', 2, 2]
    });
    const cancel = () => {
      if (!child.pid || child.exitCode !== null || child.signalCode !== null) return;
      if (supervise && child.connected) child.send('shutdown');
      else if (windows) {
        const result = spawnSync('taskkill.exe', ['/PID', String(child.pid), '/T', '/F'], { windowsHide: true, stdio: 'ignore' });
        if (result.status !== 0) child.kill();
      } else {
        try { process.kill(-child.pid, 'SIGTERM'); }
        catch (error) { if (error.code !== 'ESRCH') throw error; }
      }
    };
    signal.addEventListener('abort', cancel, { once: true });
    child.once('error', reject);
    if (onMessage) child.on('message', onMessage);
    child.once('close', code => {
      signal.removeEventListener('abort', cancel);
      if (signal.aborted) reject(signal.reason);
      else if (code !== 0 || supervise) reject(new Error(supervise ? 'The local server stopped unexpectedly.' : 'Server preparation failed.'));
      else resolve();
    });
  });
}

async function fingerprint(base, names, common) {
  const paths = [];
  async function collect(path) {
    const state = await lstat(common && path === join(base, 'lua', 'Common') ? common : path);
    if (state.isFile()) paths.push(path);
    else if (state.isDirectory()) {
      for (const entry of await readdir(path)) {
        if (entry !== '.vite' && entry !== 'node_modules') await collect(join(path, entry));
      }
    } else throw new Error(`Unexpected server file: ${path}`);
  }
  for (const name of names) await collect(join(base, name));
  paths.sort();
  const hashes = [];
  let index = 0;
  async function worker() {
    while (index < paths.length) {
      signal.throwIfAborted();
      const i = index++;
      hashes[i] = [relative(base, paths[i]), createHash('sha256').update(await readFile(paths[i])).digest('hex')];
    }
  }
  await Promise.all(Array.from({ length: Math.min(availableParallelism(), paths.length) }, worker));
  return createHash('sha256').update(JSON.stringify([process.version, process.platform, process.arch, hashes])).digest('hex');
}

async function readStamp(path) {
  try { return await readFile(path, 'utf8'); }
  catch (error) { if (error.code !== 'ENOENT') throw error; return ''; }
}

async function prepare() {
  const dependencies = ['package.json', 'package-lock.json'];
  const installStamp = join(root, 'node_modules', '.ludork-installed');
  const installHash = await fingerprint(root, dependencies);
  if (await readStamp(installStamp) !== installHash) {
    const args = ['ci', '--include=dev', '--no-audit', '--no-fund'];
    if (windows) await run(process.env.ComSpec ?? 'cmd.exe', ['/d', '/s', '/c', 'npm ' + args.join(' ')]);
    else await run('npm', args);
    await writeFile(installStamp, installHash);
  }
  const buildStamp = join(root, 'dist', '.ludork-build');
  const inputs = [...dependencies, 'backend', 'frontend', 'lua', 'third-party', 'tools', 'tsconfig.json',
    'tsconfig.build.json', 'deploy.sh', 'deploy.bat', 'README.md', '.emmyrc.json'];
  const hash = await fingerprint(root, inputs, await commonSource(root));
  const stamp = await readStamp(buildStamp);
  if (stamp.startsWith(hash + ' ')) {
    try {
      if (stamp === hash + ' ' + await fingerprint(built, ['.'])) return;
    } catch (error) { if (error.code !== 'ENOENT') throw error; }
  }
  let staging;
  try {
    await run(process.execPath, ['tools/build.mjs'], name => {
      if (/^\.LudorkServer-build-[A-Za-z0-9]{6}$/.test(name)) staging = join(root, 'dist', name);
    });
  } finally {
    if (signal.aborted && staging && (await lstat(join(root, 'dist'))).isDirectory()) {
      await rm(staging, { recursive: true, force: true, maxRetries: 5 });
    }
  }
  await writeFile(buildStamp, hash + ' ' + await fingerprint(built, ['.']));
}

async function pack(destination) {
  if (!isAbsolute(destination)) throw new Error('Supply a new absolute staging directory.');
  const { deploymentConfig } = await import('../backend/config.ts');
  const { encodeName, projectIdentifier } = await import('../backend/identity.ts');
  let input = '';
  process.stdin.setEncoding('utf8');
  for await (const chunk of process.stdin) {
    input += chunk;
    if (input.length > 65536) throw new Error('Invalid deployment settings.');
  }
  let settings;
  try { settings = JSON.parse(input); }
  catch { throw new Error('Invalid deployment settings.'); }
  const project = projectIdentifier(settings?.project);
  const config = { version: 1, projects: { [project]: deploymentConfig(settings.key, settings.password) } };
  await prepare();
  const { copyProjectLua } = await import('../backend/lua-files.ts');
  await mkdir(destination);
  await cp(built, destination, { recursive: true, filter: async path => {
    if ((await lstat(path)).isSymbolicLink()) throw new Error('The server build contains a symbolic link.');
    return !['node_modules', '.vite'].includes(basename(path))
      && !['config', 'projects', 'logs', 'data'].includes(relative(built, path));
  } });
  await mkdir(join(destination, 'config'), { mode: 0o700 });
  await writeFile(join(destination, 'config', 'projects.json'), JSON.stringify(config, null, 2) + '\n', { mode: 0o600, flag: 'wx' });
  await copyProjectLua(join(built, 'lua'), join(destination, 'projects', encodeName(project)));
}

try {
  if (!(Number(process.versions.node.split('.')[0]) >= 24)) throw new Error('Node.js 24 or newer is required.');
  if (extra.length || !argument || !['local', 'pack'].includes(operation)) throw new Error('Usage: project.mjs local <project> | pack <directory>');
  process.on('SIGINT', stop);
  process.on('SIGTERM', stop);
  if (operation === 'local') {
    process.stdin.on('end', stop);
    process.stdin.on('error', stop);
    process.stdin.resume();
    const { projectIdentifier } = await import('../backend/identity.ts');
    projectIdentifier(argument);
    await prepare();
    await run(process.execPath, [join(built, 'tools', 'start.mjs'), '--local', argument], message => {
      if (message === 'ready' && !signal.aborted) console.log('LUDORK_SERVER_READY');
    }, true);
  } else await pack(argument);
} catch (error) {
  if (!signal.aborted || operation !== 'local') {
    console.error(error instanceof Error ? error.message : 'The server command failed.');
    process.exitCode = 1;
  }
} finally {
  process.stdin.pause();
}
