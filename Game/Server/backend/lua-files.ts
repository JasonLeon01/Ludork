import { access, cp, lstat } from 'node:fs/promises';
import { basename, dirname, join } from 'node:path';

export function isSharedLuaDirectory(name: string): boolean {
  return name === 'Framework' || name === 'Common';
}

export async function copyProjectLua(source: string, destination: string): Promise<void> {
  await access(join(source, 'Main.lua'));
  await cp(source, destination, {
    recursive: true,
    force: false,
    filter: async path => {
      const name = basename(path);
      const state = await lstat(path);
      if (state.isSymbolicLink()) throw new Error(`Unexpected link in built Lua scripts: ${path}`);
      if (state.isDirectory()) return name !== 'stub' && !(dirname(path) === source && isSharedLuaDirectory(name));
      return state.isFile() && name.endsWith('.lua') && !name.endsWith('.d.lua');
    }
  });
}
