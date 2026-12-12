import { execFile, spawnSync } from 'node:child_process'
import { copyFileSync, existsSync, lstatSync, mkdirSync, readdirSync, readFileSync, renameSync, rmSync, statSync } from 'node:fs'
import { availableParallelism } from 'node:os'
import { dirname, extname, posix, relative, resolve, sep } from 'node:path'
import { fileURLToPath } from 'node:url'
import { promisify } from 'node:util'
import { root } from './build_docs_utils.mjs'
import { getDocsContentDir } from './docs_versions.mjs'

const execFileAsync = promisify(execFile)

const CONVERTIBLE_EXTENSIONS = new Set(['.png', '.jpg', '.jpeg'])
const PASSTHROUGH_EXTENSIONS = new Set(['.webp', '.svg', '.gif'])
const IGNORED_NAMES = new Set(['.DS_Store', 'Thumbs.db'])

function toPosix(path) {
  return path.replace(/\\/g, '/')
}

function listFilesRecursive(directory, base = directory) {
  if (!existsSync(directory)) return []
  const entries = readdirSync(directory, { withFileTypes: true })
  const results = []
  for (const entry of entries) {
    if (IGNORED_NAMES.has(entry.name)) continue
    const full = resolve(directory, entry.name)
    const stat = lstatSync(full)
    if (stat.isSymbolicLink()) {
      throw new Error(`Symbolic links are not allowed in image directories: ${full}`)
    }
    if (stat.isDirectory()) {
      results.push(...listFilesRecursive(full, base))
    } else if (stat.isFile()) {
      results.push({ full, rel: toPosix(relative(base, full)), stat })
    }
  }
  return results
}

function removeEmptyDirs(directory, keepRoot = true) {
  if (!existsSync(directory)) return
  for (const entry of readdirSync(directory, { withFileTypes: true })) {
    if (entry.isDirectory()) {
      removeEmptyDirs(resolve(directory, entry.name), false)
    }
  }
  if (!keepRoot && readdirSync(directory).length === 0) {
    rmSync(directory, { recursive: true, force: true })
  }
}

function probeCommand(command, args) {
  const result = spawnSync(command, args, { stdio: 'pipe', encoding: 'utf8' })
  return !result.error && result.status === 0
}

function probeFfmpegWebp() {
  const result = spawnSync('ffmpeg', ['-hide_banner', '-encoders'], { stdio: 'pipe', encoding: 'utf8' })
  return !result.error && result.status === 0 && /^\s*V\S*\s+libwebp(?:\s|$)/m.test(result.stdout || '')
}

function listVenvPythonCandidates() {
  const venvDirs = []
  if (process.env.VIRTUAL_ENV) {
    venvDirs.push(resolve(process.env.VIRTUAL_ENV))
  }
  venvDirs.push(resolve(root, '.venv'))
  const gitCommon = spawnSync('git', ['rev-parse', '--git-common-dir'], {
    cwd: root,
    stdio: 'pipe',
    encoding: 'utf8',
  })
  if (!gitCommon.error && gitCommon.status === 0 && gitCommon.stdout?.trim()) {
    const commonRoot = dirname(resolve(root, gitCommon.stdout.trim()))
    venvDirs.push(resolve(commonRoot, '.venv'))
  }

  const seen = new Set()
  const candidates = []
  const subpaths = process.platform === 'win32'
    ? [['Scripts', 'python.exe']]
    : [['bin', 'python3'], ['bin', 'python']]
  for (const dir of venvDirs) {
    for (const parts of subpaths) {
      const candidate = resolve(dir, ...parts)
      if (!seen.has(candidate) && existsSync(candidate)) {
        seen.add(candidate)
        candidates.push([candidate, []])
      }
    }
  }
  return candidates
}

function detectEncoder() {
  if (probeCommand('cwebp', ['-version'])) {
    return { kind: 'cwebp', command: 'cwebp', prefixArgs: [] }
  }
  const pythonCandidates = [
    ...listVenvPythonCandidates(),
    ...(process.platform === 'win32'
      ? [['python', []], ['py', ['-3']], ['python3', []]]
      : [['python3', []], ['python', []]]),
  ]
  for (const [command, prefixArgs] of pythonCandidates) {
    if (probeCommand(command, [...prefixArgs, '-c', 'from PIL import Image, features; assert features.check("webp")'])) {
      return { kind: 'pillow', command, prefixArgs }
    }
  }
  if (probeFfmpegWebp()) {
    return { kind: 'ffmpeg', command: 'ffmpeg', prefixArgs: [] }
  }
  throw new Error(
    'No WebP encoder found to convert images-raw/. Install cwebp (libwebp), Python Pillow (pip install pillow), or ffmpeg with libwebp support.',
  )
}

async function runPool(items, worker) {
  const limit = Math.max(1, Math.min(items.length, availableParallelism()))
  let cursor = 0
  await Promise.all(
    Array.from({ length: limit }, async () => {
      while (cursor < items.length) {
        const index = cursor++
        await worker(items[index])
      }
    }),
  )
}

function runPillowBatch(encoder, tasks) {
  const script = [
    'import json, os, sys',
    'from concurrent.futures import ThreadPoolExecutor',
    'from PIL import Image',
    'tasks = json.load(sys.stdin)',
    'def convert(task):',
    '    os.makedirs(os.path.dirname(task["tmp"]), exist_ok=True)',
    '    with Image.open(task["src"]) as im:',
    '        if task["lossless"]:',
    '            im.save(task["tmp"], format="WEBP", lossless=True, quality=100, method=6)',
    '        else:',
    '            im.save(task["tmp"], format="WEBP", quality=90, method=6)',
    '    os.replace(task["tmp"], task["dest"])',
    'workers = max(1, min(len(tasks), os.cpu_count() or 4))',
    'with ThreadPoolExecutor(max_workers=workers) as ex:',
    '    list(ex.map(convert, tasks))',
  ].join('\n')

  const result = spawnSync(encoder.command, [...encoder.prefixArgs, '-c', script], {
    input: JSON.stringify(tasks),
    encoding: 'utf8',
    stdio: ['pipe', 'pipe', 'pipe'],
  })
  if (result.error) throw result.error
  if (result.status !== 0) {
    throw new Error(`Pillow WebP conversion failed: ${result.stderr || result.stdout}`)
  }
}

async function runCliBatch(encoder, tasks) {
  await runPool(tasks, async (task) => {
    mkdirSync(dirname(task.tmp), { recursive: true })
    const args = encoder.kind === 'cwebp'
      ? (task.lossless
        ? ['-quiet', '-lossless', '-m', '6', '-q', '100', task.src, '-o', task.tmp]
        : ['-quiet', '-m', '6', '-q', '90', task.src, '-o', task.tmp])
      : (task.lossless
        ? ['-y', '-loglevel', 'error', '-i', task.src, '-c:v', 'libwebp', '-lossless', '1', '-compression_level', '6', '-q:v', '100', task.tmp]
        : ['-y', '-loglevel', 'error', '-i', task.src, '-c:v', 'libwebp', '-compression_level', '6', '-q:v', '90', task.tmp])
    try {
      await execFileAsync(encoder.command, [...encoder.prefixArgs, ...args])
      renameSync(task.tmp, task.dest)
    } catch (error) {
      rmSync(task.tmp, { force: true })
      throw error
    }
  })
}

export function validateVersionDocImages(version = 'trunk') {
  const contentDir = getDocsContentDir(version)
  const versionDir = resolve(root, contentDir)
  const docsDir = resolve(versionDir, 'docs')
  const outDir = resolve(versionDir, 'images')
  if (!existsSync(docsDir)) return

  const markdownFiles = listFilesRecursive(docsDir).filter(
    (entry) => entry.rel.endsWith('.md') && !entry.rel.startsWith('assets/'),
  )
  const imagePattern = /!\[[^\]]*\](?:\(<([^>]+)>\)|\(([^)\s]+)(?:\s+[^)]*)?\))/g
  const errors = []

  for (const entry of markdownFiles) {
    const content = readFileSync(entry.full, 'utf8')
    for (const match of content.matchAll(imagePattern)) {
      const rawRef = match[1] ?? match[2]
      if (/^(?:[a-z][a-z\d+.-]*:|\/\/|\/|#)/i.test(rawRef)) continue
      const refPath = rawRef.split(/[?#]/)[0]
      const resolved = resolve(dirname(entry.full), decodeURIComponent(refPath))
      if (!resolved.startsWith(`${outDir}${sep}`)) continue
      if (existsSync(resolved)) continue

      const ext = extname(resolved).toLowerCase()
      const webpSibling = CONVERTIBLE_EXTENSIONS.has(ext)
        ? `${resolved.slice(0, -ext.length)}.webp`
        : null
      if (webpSibling && existsSync(webpSibling)) {
        errors.push(`${contentDir}/docs/${entry.rel}: "${refPath}" should reference "${refPath.slice(0, -ext.length)}.webp"`)
      } else {
        errors.push(`${contentDir}/docs/${entry.rel}: missing image "${refPath}"`)
      }
    }
  }

  if (errors.length > 0) {
    throw new Error(`Invalid documentation image references:\n${errors.join('\n')}`)
  }
}

export async function syncDocsImages({ version = 'trunk', forceAll = false, forcePaths = new Set() } = {}) {
  const contentDir = getDocsContentDir(version)
  const versionDir = resolve(root, contentDir)
  const rawDir = resolve(versionDir, 'images-raw')
  const outDir = resolve(versionDir, 'images')

  if (!existsSync(rawDir)) {
    validateVersionDocImages(version)
    return { converted: 0, copied: 0, removed: 0 }
  }

  const normalizedForce = new Set(Array.from(forcePaths, toPosix))
  const rawFiles = listFilesRecursive(rawDir)
  const expectedRel = new Map()
  const convertTasks = []
  let copied = 0

  for (const item of rawFiles) {
    const ext = extname(item.rel).toLowerCase()
    const isConvertible = CONVERTIBLE_EXTENSIONS.has(ext)
    const isPassthrough = PASSTHROUGH_EXTENSIONS.has(ext)
    if (!isConvertible && !isPassthrough) {
      throw new Error(`Unsupported file in ${contentDir}/images-raw/: ${item.rel}`)
    }

    const targetRel = isConvertible ? `${item.rel.slice(0, -ext.length)}.webp` : item.rel
    const existingSource = expectedRel.get(targetRel)
    if (existingSource) {
      throw new Error(`Image output collision for ${contentDir}/images/${targetRel}: both ${existingSource} and ${item.rel}`)
    }
    expectedRel.set(targetRel, item.rel)

    const dest = resolve(outDir, targetRel)
    const rawGitPath = posix.join(contentDir, 'images-raw', item.rel)
    const mustUpdate = forceAll || normalizedForce.has(rawGitPath) || !existsSync(dest)
      || item.stat.mtimeMs > statSync(dest).mtimeMs + 1000

    if (isConvertible) {
      if (mustUpdate) {
        convertTasks.push({
          src: item.full,
          dest,
          tmp: `${dest}.tmp.webp`,
          lossless: ext === '.png',
        })
      }
    } else if (!existsSync(dest) || !readFileSync(item.full).equals(readFileSync(dest))) {
      mkdirSync(dirname(dest), { recursive: true })
      copyFileSync(item.full, dest)
      copied++
    }
  }

  if (convertTasks.length > 0) {
    const encoder = detectEncoder()
    if (encoder.kind === 'pillow') {
      runPillowBatch(encoder, convertTasks)
    } else {
      await runCliBatch(encoder, convertTasks)
    }
  }

  let removed = 0
  for (const existing of listFilesRecursive(outDir)) {
    if (!expectedRel.has(existing.rel)) {
      rmSync(existing.full, { force: true })
      removed++
    }
  }
  removeEmptyDirs(outDir)
  validateVersionDocImages(version)

  if (convertTasks.length || copied || removed) {
    console.log(
      `Synced ${contentDir}/images-raw -> ${contentDir}/images: ${convertTasks.length} converted to WebP, ${copied} copied, ${removed} removed.`,
    )
  }
  return { converted: convertTasks.length, copied, removed }
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const args = process.argv.slice(2)
  const forceAll = args.includes('--force')
  const versions = args.filter((arg) => arg !== '--force')
  const targets = versions.length ? versions : ['trunk']
  Promise.all(targets.map((version) => syncDocsImages({ version, forceAll }))).catch((error) => {
    console.error(error.message)
    process.exitCode = 1
  })
}
