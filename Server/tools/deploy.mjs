import { randomBytes } from 'node:crypto';
import { access, mkdir, readFile, rename, unlink, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const root = fileURLToPath(new URL('../', import.meta.url));
const [project, key, password, ...extra] = process.argv.slice(2);

try {
  if (!(Number(process.versions.node.split('.')[0]) >= 24)) throw new Error('Node.js 24 or newer is required.');
  try { await access(join(root, 'backend/main.js')); await access(join(root, 'frontend/index.html')); }
  catch { throw new Error('Deploy the built package: run npm ci and npm run build in the source checkout, then copy dist/LudorkServer to a separate deployment directory and run deploy there.'); }
  const { encodeName, projectIdentifier } = await import('../backend/identity.js');
  const { deploymentConfig } = await import('../backend/config.js');
  if (extra.length || !project || !key || !password) throw new Error('Usage: deploy <project> <key> <password>');
  projectIdentifier(project);

  const configDirectory = join(root, 'config');
  const path = join(configDirectory, 'projects.json');
  let config = { version: 1, projects: {} };
  try { config = JSON.parse(await readFile(path, 'utf8')); }
  catch (error) { if (error.code !== 'ENOENT') throw new Error('Existing configuration could not be read; it has not been replaced.', { cause: error }); }
  if (config.version !== 1 || !config.projects || typeof config.projects !== 'object' || Array.isArray(config.projects)) throw new Error('Existing configuration is invalid; it has not been replaced.');
  const settings = deploymentConfig(key, password, Object.hasOwn(config.projects, project) ? config.projects[project] : undefined);
  const entry = settings.luaEntry;

  console.log('Installing locked production dependencies...');
  const install = spawnSync(process.platform === 'win32' ? process.env.ComSpec ?? 'cmd.exe' : 'npm', process.platform === 'win32' ? ['/d', '/s', '/c', 'npm ci --omit=dev'] : ['ci', '--omit=dev'], {
    cwd: root, stdio: 'inherit', windowsHide: true
  });
  if (install.error || install.status !== 0) throw new Error('npm ci --omit=dev failed. Check Node.js 24 or newer, npm, and network access.');

  Object.defineProperty(config.projects, project, { value: settings, enumerable: true, configurable: true, writable: true });
  await mkdir(configDirectory, { recursive: true, mode: 0o700 });
  const temporary = join(configDirectory, `projects.${randomBytes(8).toString('hex')}.tmp`);
  try {
    await writeFile(temporary, JSON.stringify(config, null, 2) + '\n', { mode: 0o600, flag: 'wx' });
    await rename(temporary, path);
  } finally { await unlink(temporary).catch(() => undefined); }
  const projectDirectory = join(root, 'projects', encodeName(project));
  await mkdir(projectDirectory, { recursive: true, mode: 0o700 });
  try {
    if (entry === 'Main.lua')
    await writeFile(join(projectDirectory, 'Main.lua'), await readFile(join(root, 'lua', 'templates', 'Main.lua')), { mode: 0o600, flag: 'wx' });
  } catch (error) { if (error.code !== 'EEXIST') throw error; }
  console.log(`Configured project ${project}; existing user data was preserved.`);
  console.log(`Lua entry: projects/${encodeName(project)}/${entry} (existing logic is preserved).`);
  console.log('Run start.sh (Linux/macOS) or start.bat (Windows). Restart an existing service to load changed credentials.');
  console.log(`Viewer: http://<host>:3333/${encodeURIComponent(project)}/`);
  console.log(`Client URL: http://<host>:6666/${encodeURIComponent(project)}`);
} catch (error) {
  console.error(error instanceof Error ? error.message : 'Deployment failed.');
  process.exitCode = 1;
}
