import { existsSync, readFileSync, statSync, type Stats } from 'node:fs'
import { extname, relative, resolve, sep } from 'node:path'
import { fileURLToPath } from 'node:url'
import react from '@vitejs/plugin-react'
import sirv from 'sirv'
import { defineConfig, type Plugin } from 'vite'
import { DOCS_CONTENT_ROOT, getDocsContentDir, getDocsRoute, sortDocsVersions } from '../docs_versions.mjs'
import { readDocsManifest } from './build/readDocsManifest.ts'
import { readDocsSearchIndexes } from './build/readDocsSearchIndexes.ts'

const VIRTUAL_VERSIONS_ID = 'virtual:ludork-versions'
const RESOLVED_VIRTUAL_VERSIONS_ID = `\0${VIRTUAL_VERSIONS_ID}`
const PROJECT_DIRECTORY = fileURLToPath(new URL('.', import.meta.url))
const SITE_DIRECTORY = resolve(PROJECT_DIRECTORY, '..')
const DOCS_TEMPLATE_PATH = resolve(PROJECT_DIRECTORY, 'docs/index.html')

const DEV_IMAGE_EXTENSIONS = ['.png', '.jpg', '.jpeg', '.webp', '.svg', '.gif'] as const
const IMAGE_MIME_TYPES: Record<string, string> = {
  '.png': 'image/png',
  '.jpg': 'image/jpeg',
  '.jpeg': 'image/jpeg',
  '.webp': 'image/webp',
  '.svg': 'image/svg+xml',
  '.gif': 'image/gif',
}

function readSortedVersions(): string[] {
  return sortDocsVersions(JSON.parse(readFileSync(resolve(SITE_DIRECTORY, 'versions.json'), 'utf8')))
}

function toVersionedDocsHtml(compiledDocsHtml: string): string {
  const depthAdjusted = compiledDocsHtml
    .replace('data-site-root="../"', 'data-site-root="../../"')
    .replace(/(href|src)="\.\.\//g, '$1="../../')
  return depthAdjusted.replace(
    '  </head>',
    '    <link rel="preload" as="fetch" href="./manifest.json" crossorigin>\n  </head>',
  )
}

function stripBasePrefix(pathname: string, base: string): string {
  const normalizedBase = base === './' ? '/' : base
  if (normalizedBase !== '/' && pathname.startsWith(normalizedBase)) {
    return pathname.slice(normalizedBase.length)
  }
  return pathname.replace(/^\/+/, '')
}

function resolveRouteVersion(segment: string, versions: readonly string[]): string | null {
  const version = segment.startsWith('v') ? segment.slice(1) : segment
  return versions.includes(version) ? version : null
}

function resolveDevDocsImage(versionDir: string, encodedRelPath: string): { path: string; stat: Stats; mime: string } | null {
  let relPath: string
  try {
    relPath = decodeURIComponent(encodedRelPath)
  } catch {
    return null
  }
  if (!relPath || relPath.startsWith('/') || relPath.includes('\0')) return null
  const normalizedParts = relPath.replace(/\\/g, '/').split('/')
  if (normalizedParts.some((part) => !part || part === '.' || part === '..')) return null

  const outDir = resolve(versionDir, 'images')
  const rawDir = resolve(versionDir, 'images-raw')
  const ext = extname(relPath).toLowerCase()
  const stem = ext ? relPath.slice(0, -ext.length) : relPath

  const candidates: Array<{ path: string; dir: string; source: 'out' | 'raw' }> = [
    { path: resolve(outDir, relPath), dir: outDir, source: 'out' },
  ]
  if (ext && ext !== '.webp') {
    candidates.push({ path: resolve(outDir, `${stem}.webp`), dir: outDir, source: 'out' })
  }
  candidates.push({ path: resolve(rawDir, relPath), dir: rawDir, source: 'raw' })
  for (const candidateExt of DEV_IMAGE_EXTENSIONS) {
    candidates.push({ path: resolve(rawDir, `${stem}${candidateExt}`), dir: rawDir, source: 'raw' })
  }

  const seen = new Set<string>()
  let winner: { path: string; stat: Stats; source: 'out' | 'raw'; mime: string } | null = null

  for (const candidate of candidates) {
    if (seen.has(candidate.path)) continue
    seen.add(candidate.path)
    if (!candidate.path.startsWith(`${candidate.dir}${sep}`)) continue
    if (!existsSync(candidate.path)) continue
    const stat = statSync(candidate.path)
    if (!stat.isFile()) continue
    const mime = IMAGE_MIME_TYPES[extname(candidate.path).toLowerCase()]
    if (!mime) continue

    if (
      !winner
      || stat.mtimeMs > winner.stat.mtimeMs
      || (stat.mtimeMs === winner.stat.mtimeMs && candidate.source === 'out' && winner.source === 'raw')
    ) {
      winner = { path: candidate.path, stat, source: candidate.source, mime }
    }
  }

  return winner ? { path: winner.path, stat: winner.stat, mime: winner.mime } : null
}

function ludorkDocsPlugin(): Plugin {
  const contentRoute = (base: string, version: string) =>
    `${base === './' ? '/' : base}${getDocsContentDir(version)}`
  return {
    name: 'ludork-local-docs',
    resolveId(id) {
      if (id === VIRTUAL_VERSIONS_ID) return RESOLVED_VIRTUAL_VERSIONS_ID
    },
    load(id) {
      if (id === RESOLVED_VIRTUAL_VERSIONS_ID) {
        return `export default ${JSON.stringify(readSortedVersions())}`
      }
    },
    generateBundle: {
      order: 'post',
      handler(_, bundle) {
        const versions = readSortedVersions()
        const docsHtmlAsset = bundle['docs/index.html']
        if (!docsHtmlAsset || docsHtmlAsset.type !== 'asset' || typeof docsHtmlAsset.source !== 'string') {
          throw new Error('Missing built docs/index.html template asset.')
        }
        const versionedHtml = toVersionedDocsHtml(docsHtmlAsset.source)
        delete bundle['docs/index.html']

        for (const version of versions) {
          this.emitFile({
            type: 'asset',
            fileName: `${getDocsRoute(version)}index.html`,
            source: versionedHtml,
          })
        }

        const manifests = readDocsManifest(SITE_DIRECTORY, versions)
        for (const [version, versionManifest] of Object.entries(manifests)) {
          this.emitFile({
            type: 'asset',
            fileName: `${getDocsRoute(version)}manifest.json`,
            source: `${JSON.stringify(versionManifest)}\n`,
          })
        }

        for (const index of readDocsSearchIndexes(SITE_DIRECTORY, manifests)) {
          this.emitFile({
            type: 'asset',
            fileName: `${getDocsRoute(index.version)}search-index.${index.language}.json`,
            source: `${JSON.stringify(index, null, 2)}\n`,
          })
        }
      },
    },
    configureServer(server) {
      const versions = readSortedVersions()
      server.watcher.add(resolve(SITE_DIRECTORY, 'versions.json'))

      // Resolve dev images by timestamp across images/ (WebP) and images-raw/ (PNG/JPG/etc.)
      server.middlewares.use((req, res, next) => {
        if (!req.url || (req.method !== 'GET' && req.method !== 'HEAD')) return next()
        const requestUrl = new URL(req.url, 'http://localhost')
        const routePath = stripBasePrefix(requestUrl.pathname, server.config.base)
        const imageMatch = routePath.match(new RegExp(`^${DOCS_CONTENT_ROOT}/(trunk|\\d+\\.\\d+)/images/(.+)$`))
        if (!imageMatch) return next()

        const activeVersions = readSortedVersions()
        const version = imageMatch[1]
        if (!activeVersions.includes(version)) return next()

        const resolved = resolveDevDocsImage(resolve(SITE_DIRECTORY, getDocsContentDir(version)), imageMatch[2])
        if (!resolved) return next()

        const etag = `W/"${resolved.stat.size}-${Math.trunc(resolved.stat.mtimeMs)}"`
        res.setHeader('Content-Type', resolved.mime)
        res.setHeader('Cache-Control', 'no-cache')
        res.setHeader('ETag', etag)
        if (req.headers['if-none-match'] === etag) {
          res.statusCode = 304
          res.end()
          return
        }
        if (req.method === 'HEAD') {
          res.end()
          return
        }
        res.end(readFileSync(resolved.path))
      })

      for (const version of versions) {
        const source = resolve(SITE_DIRECTORY, getDocsContentDir(version))
        server.watcher.add(source)
        server.middlewares.use(contentRoute(server.config.base, version), sirv(source, { dev: true, etag: true }))
      }

      const reloadIfDocsContent = (file: string) => {
        const rel = relative(SITE_DIRECTORY, file)
        if (readSortedVersions().some((version) => rel.startsWith(`${getDocsContentDir(version).replace(/\//g, sep)}${sep}`))) {
          server.ws.send({ type: 'full-reload' })
        }
      }
      server.watcher.once('ready', () => {
        server.watcher.on('add', reloadIfDocsContent)
        server.watcher.on('unlink', reloadIfDocsContent)
      })

      server.middlewares.use(async (req, res, next) => {
        if (!req.url) return next()
        const requestUrl = new URL(req.url, 'http://localhost')
        const routePath = stripBasePrefix(requestUrl.pathname, server.config.base)
        const activeVersions = readSortedVersions()

        const manifestMatch = routePath.match(/^docs\/(trunk|v\d+\.\d+)\/manifest\.json$/)
        if (manifestMatch) {
          const version = resolveRouteVersion(manifestMatch[1], activeVersions)
          if (version) {
            const manifest = readDocsManifest(SITE_DIRECTORY, [version])[version]
            res.setHeader('Content-Type', 'application/json; charset=utf-8')
            res.end(`${JSON.stringify(manifest)}\n`)
            return
          }
        }

        const searchMatch = routePath.match(/^docs\/(trunk|v\d+\.\d+)\/search-index\.([^/]+)\.json$/)
        if (searchMatch) {
          const version = resolveRouteVersion(searchMatch[1], activeVersions)
          if (version) {
            const manifests = readDocsManifest(SITE_DIRECTORY, [version])
            const found = readDocsSearchIndexes(SITE_DIRECTORY, manifests)
              .find((entry) => entry.language === searchMatch[2])
            if (found) {
              res.setHeader('Content-Type', 'application/json; charset=utf-8')
              res.end(`${JSON.stringify(found, null, 2)}\n`)
              return
            }
          }
        }

        const docsPageMatch = routePath.match(/^docs\/(trunk|v\d+\.\d+)(\/(?:index\.html)?)?$/)
        if (docsPageMatch) {
          const version = resolveRouteVersion(docsPageMatch[1], activeVersions)
          if (version) {
            if (!docsPageMatch[2]) {
              res.statusCode = 302
              res.setHeader('Location', `${requestUrl.pathname}/${requestUrl.search}`)
              res.end()
              return
            }
            const template = readFileSync(DOCS_TEMPLATE_PATH, 'utf8')
              .replace('data-site-root="../"', 'data-site-root="../../"')
            const transformed = await server.transformIndexHtml(req.url, template)
            res.setHeader('Content-Type', 'text/html; charset=utf-8')
            res.end(transformed)
            return
          }
        }

        next()
      })
    },
    configurePreviewServer(server) {
      for (const version of readSortedVersions()) {
        server.middlewares.use(
          contentRoute(server.config.base, version),
          sirv(resolve(SITE_DIRECTORY, getDocsContentDir(version)), { dev: true, etag: true }),
        )
      }
    },
    handleHotUpdate(context) {
      const path = relative(SITE_DIRECTORY, context.file)
      const versions = readSortedVersions()
      if (path === 'versions.json') {
        const module = context.server.moduleGraph.getModuleById(RESOLVED_VIRTUAL_VERSIONS_ID)
        if (module) context.server.moduleGraph.invalidateModule(module)
        context.server.ws.send({ type: 'full-reload' })
        return []
      }
      if (!versions.some((version) => path.startsWith(`${getDocsContentDir(version).replace(/\//g, sep)}${sep}`))) return
      context.server.ws.send({ type: 'full-reload' })
      return []
    },
  }
}

export default defineConfig({
  appType: 'mpa',
  base: './',
  plugins: [react(), ludorkDocsPlugin()],
  build: {
    rolldownOptions: {
      input: {
        home: resolve(PROJECT_DIRECTORY, 'index.html'),
        about: resolve(PROJECT_DIRECTORY, 'about/index.html'),
        notices: resolve(PROJECT_DIRECTORY, 'notices/index.html'),
        credits: resolve(PROJECT_DIRECTORY, 'credits/index.html'),
        docs: DOCS_TEMPLATE_PATH,
      },
    },
  },
})
