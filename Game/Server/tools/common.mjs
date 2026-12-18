import { lstat, readlink, realpath } from 'node:fs/promises';
import { join, relative, resolve } from 'node:path';

async function state(path) {
  try { return await lstat(path); }
  catch (error) { if (error.code !== 'ENOENT') throw error; }
}

export async function commonSource(root) {
  const server = await realpath(root);
  const lua = join(server, 'lua');
  const entry = join(lua, 'Common');
  const target = resolve(server, '../Scripts/Common');
  if (!(await lstat(lua)).isDirectory()) throw new Error(`Invalid Lua directory: ${lua}`);
  const current = await state(entry);
  if (!(await state(target))?.isDirectory() || await realpath(target) !== target) {
    throw new Error(`Expected a real Common directory: ${target}`);
  }
  if (!current?.isSymbolicLink() || await readlink(entry) !== relative(lua, target) || await realpath(entry) !== target) {
    throw new Error(`Invalid Common link: ${entry}`);
  }
  return target;
}
