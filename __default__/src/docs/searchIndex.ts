import { getDocsRoute } from '../../../docs_versions.mjs'
import { getSiteRoot } from '../data/site'
import type { LanguageKey } from '../i18n/languages'

export type DocsSearchDocument = {
  key: string
  title: string
  path: string
  content: string
}

export type DocsSearchIndex = {
  version: string
  language: string
  documents: DocsSearchDocument[]
}

export type DocsSearchMatch = {
  document: DocsSearchDocument
  sectionLabel: string
  heading: string | null
  headingId: string | null
  snippet: string
  score: number
}

export type HighlightSegment = {
  text: string
  match: boolean
}

type PreparedHeading = {
  text: string
  textLower: string
  id: string
}

type PreparedDocument = {
  document: DocsSearchDocument
  titleLower: string
  contentLower: string
  headings: PreparedHeading[]
}

const loadedIndexes = new Map<string, DocsSearchIndex>()
const pendingIndexes = new Map<string, Promise<DocsSearchIndex>>()
const preparedIndexes = new WeakMap<DocsSearchIndex, PreparedDocument[]>()

function cacheKey(version: string, language: LanguageKey): string {
  return `${version}:${language}`
}

export function getLoadedDocsSearchIndex(version: string, language: LanguageKey): DocsSearchIndex | null {
  return loadedIndexes.get(cacheKey(version, language)) ?? null
}

export function loadDocsSearchIndex(version: string, language: LanguageKey): Promise<DocsSearchIndex> {
  const key = cacheKey(version, language)
  const cached = loadedIndexes.get(key)
  if (cached) return Promise.resolve(cached)
  const pending = pendingIndexes.get(key)
  if (pending) return pending

  const url = new URL(`${getDocsRoute(version)}search-index.${encodeURIComponent(language)}.json`, getSiteRoot())
  const request = fetch(url)
    .then(async (response) => {
      if (!response.ok) throw new Error(`HTTP ${response.status}`)
      if (response.headers.get('content-type')?.includes('text/html')) {
        throw new Error('Unexpected HTML response')
      }
      const data = await response.json() as DocsSearchIndex
      loadedIndexes.set(key, data)
      getPreparedDocuments(data)
      return data
    })
    .finally(() => {
      pendingIndexes.delete(key)
    })

  pendingIndexes.set(key, request)
  return request
}

function stripInlineMarkdown(text: string): string {
  return text
    .split(/(`+[^`]+`+)/g)
    .map((part, index) => {
      if (index % 2 === 1) {
        return part.replace(/^`+|`+$/g, '')
      }
      return part
        .replace(/!\[([^\]]*)\]\([^)]*\)/g, '$1')
        .replace(/\[([^\]]+)\]\([^)]*\)/g, '$1')
        .replace(/\\([\\`*_{}[\]()#+\-.!~|])/g, '$1')
        .replace(/(\*\*|__|~~)(.+?)\1/g, '$2')
        .replace(/(^|[^\p{L}\p{N}])([*_])([^*\n]+?)\2(?=$|[^\p{L}\p{N}])/gu, '$1$3')
        .replace(/<\/?[a-z][^>]*>/gi, '')
    })
    .join('')
}

// rehype-slug slugs the heading's text as written, so non-breaking spaces are dropped
// rather than turned into separators. Collapsing them first would produce different ids.
function headingSlugSource(rawHeading: string): string {
  return stripInlineMarkdown(rawHeading.replace(/\s+#+\s*$/, '')).trim()
}

function cleanHeadingText(rawHeading: string): string {
  return headingSlugSource(rawHeading).replace(/\s+/g, ' ')
}

function stripMarkdownLine(line: string): string {
  const withoutBlock = line
    .replace(/^\s*#{1,6}\s+/, '')
    .replace(/^\s*>\s*/, '')
    .replace(/^\s*(?:[-*+]|\d+\.)\s+/, '')
  return stripInlineMarkdown(withoutBlock)
    .replace(/\|/g, ' ')
    .replace(/\s+/g, ' ')
    .trim()
}

function createHeadingSlugger(): (value: string) => string {
  const occurrences = new Map<string, number>()
  return (value: string): string => {
    const original = value
      .toLowerCase()
      .replace(/[^\p{L}\p{M}\p{N}\p{Pc} -]/gu, '')
      .replace(/ /g, '-')
    let result = original
    while (occurrences.has(result)) {
      const next = (occurrences.get(original) ?? 0) + 1
      occurrences.set(original, next)
      result = `${original}-${next}`
    }
    occurrences.set(result, 0)
    return result
  }
}

function extractDocumentHeadings(content: string): PreparedHeading[] {
  const headings: PreparedHeading[] = []
  const slug = createHeadingSlugger()
  let inCodeFence = false

  for (const rawLine of content.split('\n')) {
    const trimmed = rawLine.trim()
    if (/^(`{3,}|~{3,})/.test(trimmed)) {
      inCodeFence = !inCodeFence
      continue
    }
    if (inCodeFence) continue
    const match = trimmed.match(/^(#{1,6})\s+(.+)$/)
    if (!match) continue
    const level = match[1].length
    const text = cleanHeadingText(match[2])
    if (!text) continue
    const id = slug(headingSlugSource(match[2]))
    if (level >= 2) {
      headings.push({ text, textLower: text.toLocaleLowerCase(), id })
    }
  }
  return headings
}

function getPreparedDocuments(index: DocsSearchIndex): PreparedDocument[] {
  const existing = preparedIndexes.get(index)
  if (existing) return existing

  const prepared = index.documents.map((document) => ({
    document,
    titleLower: document.title.toLocaleLowerCase(),
    contentLower: document.content.toLocaleLowerCase(),
    headings: extractDocumentHeadings(document.content),
  }))
  preparedIndexes.set(index, prepared)
  return prepared
}

function extractSectionLabel(path: string, language: LanguageKey): string {
  const prefix = `docs/${language}/`
  const relative = path.startsWith(prefix) ? path.slice(prefix.length) : path
  const parts = relative.split('/')
  if (parts.length <= 1) return ''
  return parts.slice(0, -1).join(' / ')
}

function buildSnippetAndHeading(
  content: string,
  terms: readonly string[],
): { heading: string | null; headingId: string | null; snippet: string } {
  const lines = content.split('\n')
  const slug = createHeadingSlugger()
  let inCodeFence = false
  let currentHeading: { text: string; id: string; hits: number } | null = null
  let bestHeadingMatch: { text: string; id: string; hits: number; firstBodyLine: string } | null = null
  let bestBodyHeading: { text: string; id: string } | null = null
  let bestBodyLine = ''
  let bestBodyHits = 0
  let bestBodyScore = -1
  let fallbackLine = ''

  for (const rawLine of lines) {
    const trimmed = rawLine.trim()
    if (/^(`{3,}|~{3,})/.test(trimmed)) {
      inCodeFence = !inCodeFence
      continue
    }
    if (!inCodeFence) {
      const headingMatch = trimmed.match(/^(#{1,6})\s+(.+)$/)
      if (headingMatch) {
        const level = headingMatch[1].length
        const text = cleanHeadingText(headingMatch[2])
        if (text) {
          const id = slug(headingSlugSource(headingMatch[2]))
          if (level >= 2) {
            const lower = text.toLocaleLowerCase()
            let hits = 0
            for (const term of terms) {
              if (lower.includes(term)) hits++
            }
            currentHeading = { text, id, hits }
            if (hits > 0 && (!bestHeadingMatch || hits > bestHeadingMatch.hits)) {
              bestHeadingMatch = { text, id, hits, firstBodyLine: '' }
            }
          }
        }
        continue
      }
    }
    const clean = inCodeFence ? trimmed.replace(/\s+/g, ' ') : stripMarkdownLine(rawLine)
    if (!clean) continue
    if (!fallbackLine) {
      fallbackLine = clean
    }
    if (bestHeadingMatch && !bestHeadingMatch.firstBodyLine && currentHeading?.id === bestHeadingMatch.id) {
      bestHeadingMatch.firstBodyLine = clean
    }

    const lower = clean.toLocaleLowerCase()
    let hits = 0
    for (const term of terms) {
      if (lower.includes(term)) hits++
    }
    if (hits > 0) {
      const headingBonus = currentHeading && currentHeading.hits > 0 ? 3 : 0
      const score = hits * 10 + (inCodeFence ? 0 : 2) + headingBonus
      if (score > bestBodyScore) {
        bestBodyScore = score
        bestBodyHits = hits
        bestBodyLine = clean
        bestBodyHeading = currentHeading ? { text: currentHeading.text, id: currentHeading.id } : null
      }
    }
  }

  const preferHeadingMatch = Boolean(bestHeadingMatch && bestHeadingMatch.hits > bestBodyHits)
  const chosenHeading = preferHeadingMatch ? bestHeadingMatch : bestBodyHeading ?? bestHeadingMatch
  const source = preferHeadingMatch
    ? (bestHeadingMatch?.firstBodyLine || bestBodyLine || fallbackLine)
    : (bestBodyLine || bestHeadingMatch?.firstBodyLine || fallbackLine)
  const heading = chosenHeading?.text ?? null
  const headingId = chosenHeading?.id ?? null
  if (!source) return { heading, headingId, snippet: '' }

  const maxLength = 160
  if (source.length <= maxLength) {
    return { heading, headingId, snippet: source }
  }

  const lower = source.toLocaleLowerCase()
  let firstMatch = -1
  for (const term of terms) {
    const idx = lower.indexOf(term)
    if (idx !== -1 && (firstMatch === -1 || idx < firstMatch)) {
      firstMatch = idx
    }
  }
  const start = firstMatch > 48 ? Math.max(0, firstMatch - 48) : 0
  const end = Math.min(source.length, start + maxLength)
  const prefix = start > 0 ? '…' : ''
  const suffix = end < source.length ? '…' : ''
  return {
    heading,
    headingId,
    snippet: `${prefix}${source.slice(start, end).trim()}${suffix}`,
  }
}

export function tokenizeSearchQuery(rawQuery: string): string[] {
  return rawQuery
    .trim()
    .toLocaleLowerCase()
    .split(/\s+/)
    .filter(Boolean)
}

export function searchDocsIndex(
  index: DocsSearchIndex,
  language: LanguageKey,
  rawQuery: string,
  limit = 24,
): DocsSearchMatch[] {
  const terms = tokenizeSearchQuery(rawQuery)
  if (!terms.length) return []

  const fullQuery = terms.join(' ')
  const prepared = getPreparedDocuments(index)
  const candidates: Array<{ prepared: PreparedDocument; score: number }> = []

  for (const entry of prepared) {
    let matchesAll = true
    let titleMatches = 0
    let bodyMatches = 0

    for (const term of terms) {
      const inTitle = entry.titleLower.includes(term)
      const inBody = entry.contentLower.includes(term)
      if (!inTitle && !inBody) {
        matchesAll = false
        break
      }
      if (inTitle) titleMatches++
      if (inBody) bodyMatches++
    }
    if (!matchesAll) continue

    let score = titleMatches * 40 + bodyMatches * 10
    if (entry.titleLower === fullQuery) score += 200
    else if (entry.titleLower.startsWith(fullQuery)) score += 120
    else if (entry.titleLower.includes(fullQuery)) score += 80
    else if (entry.contentLower.includes(fullQuery)) score += 30

    if (entry.headings.some((heading) => terms.some((term) => heading.textLower.includes(term)))) {
      score += 25
    }

    candidates.push({ prepared: entry, score })
  }

  candidates.sort((left, right) => right.score - left.score)
  return candidates.slice(0, limit).map(({ prepared: entry, score }) => {
    const { heading, headingId, snippet } = buildSnippetAndHeading(entry.document.content, terms)
    return {
      document: entry.document,
      sectionLabel: extractSectionLabel(entry.document.path, language),
      heading,
      headingId,
      snippet,
      score,
    }
  })
}

export function splitHighlightSegments(text: string, rawQuery: string): HighlightSegment[] {
  const terms = tokenizeSearchQuery(rawQuery)
  if (!text || !terms.length) return [{ text, match: false }]

  const lower = text.toLocaleLowerCase()
  const ranges: Array<[number, number]> = []
  for (const term of terms) {
    let offset = 0
    while (offset < lower.length) {
      const index = lower.indexOf(term, offset)
      if (index === -1) break
      ranges.push([index, index + term.length])
      offset = index + term.length
    }
  }
  if (!ranges.length) return [{ text, match: false }]

  ranges.sort((a, b) => a[0] - b[0] || b[1] - a[1])
  const merged: Array<[number, number]> = []
  for (const [start, end] of ranges) {
    const previous = merged[merged.length - 1]
    if (previous && start <= previous[1]) {
      previous[1] = Math.max(previous[1], end)
    } else {
      merged.push([start, end])
    }
  }

  const segments: HighlightSegment[] = []
  let cursor = 0
  for (const [start, end] of merged) {
    if (start > cursor) segments.push({ text: text.slice(cursor, start), match: false })
    segments.push({ text: text.slice(start, end), match: true })
    cursor = end
  }
  if (cursor < text.length) segments.push({ text: text.slice(cursor), match: false })
  return segments
}
