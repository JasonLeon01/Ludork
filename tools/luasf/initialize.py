from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import platform
import sys
import tempfile
from concurrent.futures import CancelledError, ThreadPoolExecutor


GENERATOR = Path(__file__).resolve().parent
REPOSITORY = GENERATOR.parents[1]
sys.path.insert(0, str(REPOSITORY))

from Toolchain.cpp_dependencies.prepare import RecoveryError, publish_sources
from Toolchain.cpp_dependencies.session import PreparationSession, project_lock
from Toolchain.file_replace import remove_tree
from Toolchain.file_workers import process_worker_count
from Toolchain.path_utils import is_link


MARKER = '.ludork-version'
PROJECTS = ('LuaSF', 'LuaGlue')
REQUIRED = ('LuaSF/CMakeLists.txt', 'LuaSF/LuaSF.cpp', 'LuaSF/include/LuaSF.hpp',
            'LuaSF/include/LuaSFValueTraits.hpp', 'LuaSF/callback_codecs.json',
            'LuaSF/sfml_api.json', 'LuaSF/binding_order.json', 'LuaSF/tools/lua_stub_dump.cpp',
            'LuaSF/LICENSE', 'LuaGlue/CMakeLists.txt', 'LuaGlue/include/LuaGlue/LuaGlue.hpp',
            'LuaGlue/src/Binding.cpp', 'LuaGlue/LICENSE')


def tree_hash(roots: dict[str, Path]) -> str:
    entries = sorted((f'{name}/{path.relative_to(root).as_posix()}', path)
                     for name, root in roots.items() for path in root.rglob('*')
                     if path.is_file() and path.name != MARKER and '__pycache__' not in path.parts)
    if not entries:
        raise ValueError('No LuaSF generation inputs were found.')

    def file_hash(entry: tuple[str, Path]) -> bytes:
        name, path = entry
        with path.open('rb') as stream:
            return name.encode('utf-8') + b'\0' + hashlib.file_digest(stream, 'sha256').digest()

    digest = hashlib.sha256()
    with ThreadPoolExecutor(max_workers=min(len(entries), process_worker_count())) as pool:
        for part in pool.map(file_hash, entries):
            digest.update(part)
    return digest.hexdigest()


def output_hash(root: Path) -> str:
    return tree_hash({name: root / name for name in PROJECTS})


def current(root: Path, inputs: str) -> bool:
    if not all((root / path).is_file() for path in REQUIRED):
        return False
    markers = [root / name / MARKER for name in PROJECTS]
    if not all(path.is_file() for path in markers):
        return False
    values = {path.read_text(encoding='utf-8').strip() for path in markers}
    if len(values) != 1 or not next(iter(values)).startswith(inputs + ':'):
        return False
    return values == {f'{inputs}:{output_hash(root)}'}


def environment(session: PreparationSession) -> Path:
    root = REPOSITORY / '.tools' / 'luasf-python'
    python = root / ('Scripts/python.exe' if os.name == 'nt' else 'bin/python')
    requirements = GENERATOR / 'requirements.txt'
    stamp = root / '.requirements.sha256'
    expected = hashlib.sha256(requirements.read_bytes()).hexdigest()
    with project_lock(root):
        if not python.is_file():
            session.run([sys.executable, '-m', 'venv', str(root)])
        if not stamp.is_file() or stamp.read_text(encoding='utf-8').strip() != expected:
            session.run([str(python), '-m', 'pip', '--disable-pip-version-check', 'install', '-r', str(requirements)])
            stamp.write_text(expected + '\n', encoding='utf-8')
    return python


def initialize(project: Path) -> None:
    if sys.version_info[:2] != (3, 12):
        raise RuntimeError('LuaSF source initialization requires Python 3.12 from tools/setup_python.')
    project = project.resolve(strict=True)
    root = project / 'Engine' / 'ThirdParty'
    include = root / 'SFML' / 'include'
    for path in (project / 'Engine', root, root / 'SFML', include, *(root / name for name in PROJECTS)):
        if is_link(path):
            raise ValueError(f'Unexpected link in native dependency layout: {path}')
    if not (include / 'SFML' / 'Config.hpp').is_file():
        raise ValueError(f'SFML-ME headers not found at {include}. Prepare the SFML source dependency first.')
    session = PreparationSession()
    with project_lock(project), session.signals():
        roots = {'generator': GENERATOR, 'include': include}
        source_hash = tree_hash(roots)
        inputs = f'{platform.system()}-{platform.machine()}-{source_hash}'
        if current(root, inputs):
            print('Using matching LuaSF and LuaGlue sources.', flush=True)
            return
        python = environment(session)
        work = Path(tempfile.mkdtemp(prefix='.ludork-luasf-', dir=root))
        preserve = False
        try:
            session.run([str(python), '-B', str(GENERATOR / 'generate.py'), str(include), str(work)])
            for relative in REQUIRED:
                if not (work / relative).is_file():
                    raise ValueError(f'LuaSF generation did not produce {relative}')
            if source_hash != tree_hash(roots):
                raise RuntimeError('LuaSF generation inputs changed during initialization. Run it again.')
            marker = f'{inputs}:{output_hash(work)}\n'
            for name in PROJECTS:
                (work / name / MARKER).write_text(marker, encoding='utf-8', newline='\n')
            publish_sources([(work / name, root / name) for name in PROJECTS], work, session)
        except RecoveryError:
            preserve = True
            raise
        finally:
            if not preserve:
                remove_tree(work)
    print(f'LuaSF and LuaGlue sources are ready in {root}.', flush=True)


def main() -> int:
    parser = argparse.ArgumentParser(description='Generate the LuaSF and LuaGlue source projects from installed SFML-ME headers.')
    parser.add_argument('project', type=Path)
    args = parser.parse_args()
    try:
        initialize(args.project)
        return 0
    except (KeyboardInterrupt, CancelledError):
        print('LuaSF initialization cancelled.', file=sys.stderr)
        return 130
    except (OSError, RuntimeError, ValueError) as error:
        print(f'LuaSF initialization failed: {error}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    raise SystemExit(main())
