import { randomBytes } from 'node:crypto';
import { access, mkdir, rename, unlink, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const root = fileURLToPath(new URL('../', import.meta.url));
const [project, key, password, gamePort, managementPort, ...extra] = process.argv.slice(2);

try {
  if (!(Number(process.versions.node.split('.')[0]) >= 24)) throw new Error('Node.js 24 or newer is required.');
  try { await access(join(root, 'backend/main.js')); await access(join(root, 'frontend/index.html')); }
  catch { throw new Error('Deploy the built package: run npm ci and npm run build in the source checkout, then copy dist/LudorkServer to a separate deployment directory and run deploy there.'); }
  const { encodeName } = await import('../backend/identity.js');
  const { configPath, deploymentConfig, loadConfig } = await import('../backend/config.js');
  if (extra.length || !project || !key || !password || !/^\d+$/.test(gamePort) || !/^\d+$/.test(managementPort)) {
    throw new Error('Usage: deploy <project> <key> <password> <gamePort> <managementPort>');
  }

  const configDirectory = join(root, 'config');
  let existing;
  try { existing = await loadConfig(); }
  catch (error) {
    if (error.code !== 'ENOENT') throw new Error('Existing configuration is invalid; it has not been replaced.', { cause: error });
  }
  const config = deploymentConfig(project, key, password, Number(gamePort), Number(managementPort), existing);
  const entry = config.luaEntry;

  console.log('Installing locked production dependencies...');
  const install = spawnSync(process.platform === 'win32' ? process.env.ComSpec ?? 'cmd.exe' : 'npm', process.platform === 'win32' ? ['/d', '/s', '/c', 'npm ci --omit=dev'] : ['ci', '--omit=dev'], {
    cwd: root, stdio: 'inherit', windowsHide: true
  });
  if (install.error || install.status !== 0) throw new Error('npm ci --omit=dev failed. Check Node.js 24 or newer, npm, and network access.');

  const projectDirectory = join(root, 'projects', encodeName(project));
  await mkdir(projectDirectory, { recursive: true, mode: 0o700 });
  if (entry === 'Main.lua') {
    const { copyProjectLua } = await import('../backend/lua-files.js');
    await copyProjectLua(join(root, 'lua'), projectDirectory);
  }

  await mkdir(configDirectory, { recursive: true, mode: 0o700 });
  const temporary = join(configDirectory, `project.${randomBytes(8).toString('hex')}.tmp`);
  try {
    await writeFile(temporary, JSON.stringify(config, null, 2) + '\n', { mode: 0o600, flag: 'wx' });
    await rename(temporary, configPath);
  } finally { await unlink(temporary).catch(() => undefined); }
  console.log(`Configured project ${project}; existing user data was preserved.`);
  console.log(`Lua entry: projects/${encodeName(project)}/${entry} (existing logic is preserved).`);
  console.log('Run start.sh (Linux/macOS) or start.bat (Windows). Restart an existing service to load changed credentials.');
  console.log(`Viewer: http://<host>:${config.managementPort}/`);
  console.log(`Client URL: http://<host>:${config.gamePort}`);
} catch (error) {
  console.error(error instanceof Error ? error.message : 'Deployment failed.');
  process.exitCode = 1;
}
