import { getSiteAssetUrl, getSitePageHref, LUDORK_LINKS, type SitePage } from '../data/site'
import type { LanguageKey } from '../i18n/languages'
import { LUDORK_SITE_MESSAGES } from '../i18n/messages'
import { ChevronLeftIcon, GitHubIcon, MenuIcon, SearchIcon } from './Icons'
import LanguageSelect from './LanguageSelect'
import ThemeToggle from './ThemeToggle'

type HeaderProps = {
  page: SitePage
  language: LanguageKey
  onLanguageChange?: (language: LanguageKey) => void
  onToggleNavigation?: () => void
  navigationExpanded?: boolean
  onOpenSearch?: () => void
}

export default function Header({
  page,
  language,
  onLanguageChange,
  onToggleNavigation,
  navigationExpanded = false,
  onOpenSearch,
}: HeaderProps) {
  const messages = LUDORK_SITE_MESSAGES[language]
  return (
    <header className="ludork-header">
      <a className="ludork-skip-link" href="#main-content">{messages.skipToContent}</a>
      <div className="ludork-header-inner">
        <div className="ludork-header-brand">
          {onToggleNavigation && (
            <button
              className="ludork-navigation-toggle"
              type="button"
              onClick={onToggleNavigation}
              aria-label={navigationExpanded ? messages.docs.collapseSidebar : messages.docs.expandSidebar}
              aria-expanded={navigationExpanded}
              aria-controls="document-navigation"
            >
              {navigationExpanded ? <ChevronLeftIcon /> : <MenuIcon />}
            </button>
          )}
          <a className="ludork-brand" href={getSitePageHref('home', language)} aria-label="Ludork">
            <img src={getSiteAssetUrl('favicon.svg')} width="36" height="36" alt="" />
            <span className="ludork-brand-copy">
              <span>Ludork</span>
              <span className="ludork-brand-description" lang="en">{messages.footer.description}</span>
            </span>
          </a>
        </div>
        <nav className="ludork-navigation" aria-label={messages.navigation.label}>
          {(['home', 'docs', 'about'] as const).map((item) => (
            <a
              key={item}
              href={getSitePageHref(item, language)}
              aria-current={item === page ? 'page' : undefined}
            >
              {messages.navigation[item]}
            </a>
          ))}
          <a href={LUDORK_LINKS.repository} aria-label={messages.navigation.repository}>
            <GitHubIcon size={18} />GitHub
          </a>
        </nav>
        <div className="ludork-header-utilities">
          {onOpenSearch && (
            <button
              type="button"
              className="ludork-theme-toggle ludork-header-search"
              onClick={onOpenSearch}
              aria-label={messages.docs.searchButton}
              title={messages.docs.searchButton}
            >
              <SearchIcon size={18} />
            </button>
          )}
          <ThemeToggle language={language} />
          {onLanguageChange && <LanguageSelect language={language} onChange={onLanguageChange} />}
        </div>
      </div>
    </header>
  )
}
