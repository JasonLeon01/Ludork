import { lstat, realpath, symlink } from 'node:fs/promises';
import { join, relative, resolve } from 'node:path';

async function state(path) {
  try { return await lstat(path); }
  catch (error) { if (error.code !== 'ENOENT') throw error; }
}

export async function commonSource(root) {
  const server = await realpath(root);
  const lua = join(server, 'lua');
  const entry = join(lua, 'Common');
  const project = resolve(server, '..');
  const inProject = (await state(join(project, 'Main.proj')))?.isFile();
  const scripts = join(project, inProject ? 'Scripts' : 'Game/Scripts');
  const target = join(scripts, 'Common');
  if (!(await lstat(lua)).isDirectory()) throw new Error(`Invalid Lua directory: ${lua}`);
  const current = await state(entry);
  if (current?.isDirectory()) {
    if (inProject) throw new Error(`Expected a link to Scripts/Common: ${entry}`);
    return entry;
  }
  if (!(await state(target))?.isDirectory() || await realpath(target) !== target) {
    throw new Error(`Expected a real Common directory: ${target}`);
  }
  if (!current) {
    if (process.platform === 'win32') await symlink(target, entry, 'junction');
    else await symlink(relative(lua, target), entry, 'dir');
  } else if (!current.isSymbolicLink() || await realpath(entry) !== target) {
    throw new Error(`Invalid Common link: ${entry}`);
  }
  return target;
}
