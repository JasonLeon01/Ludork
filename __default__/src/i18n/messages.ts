import type { LanguageKey } from './languages'

const HOME_SLOGAN = [
  'Dream something new',
  'Bring something fresh',
  'Make something out of imagination',
] as const

const FOOTER_DESCRIPTION = 'A tilemap RPG Engine for the next generation'

export type SiteMessages = {
  navigation: { home: string; docs: string; about: string; repository: string; label: string }
  version: string
  developmentVersion: string
  language: string
  theme: { system: string; light: string; dark: string; switchLabel: string }
  skipToContent: string
  download: string
  home: {
    eyebrow: string
    description: string
    slogan: readonly [string, string, string]
    imageAlt: string
    imageEditorLabel: string
    imageGameLabel: string
    editorPlatforms: string
    gamePlatforms: string
  }
  about: { title: string; description: string; eyebrow: string }
  notices: { title: string; description: string }
  credits: { title: string; description: string }
  acknowledgements: { title: string }
  footer: { description: string; license: string; notices: string; feedback: string; source: string; iconCredits: string }
  docs: {
    title: string
    description: string
    sections: string
    faq: string
    filterTitles: string
    noMatchingTitles: string
    expandSidebar: string
    collapseSidebar: string
    selectDocument: string
    loading: string
    loadError: string
    retry: string
    onThisPage: string
    expandHeadings: string
    collapseHeadings: string
    searchButton: string
    searchPlaceholder: string
    searchLoading: string
    searchError: string
    searchEmpty: string
    searchNoResults: string
    searchResultsCount: string
    searchNavigateHint: string
    searchOpenHint: string
    searchCloseHint: string
    searchClear: string
    copyCode: string
    copied: string
    copyHeadingLink: string
    previousPage: string
    nextPage: string
    breadcrumbs: string
    pagination: string
    zoomImage: string
    closePreview: string
  }
}

export const LUDORK_SITE_MESSAGES = {
  en_GB: {
    navigation: { home: 'Home', docs: 'Documentation', about: 'About', repository: 'GitHub repository', label: 'Main navigation' },
    version: 'Version',
    developmentVersion: 'trunk (development)',
    language: 'Language',
    theme: {
      system: 'System',
      light: 'Light',
      dark: 'Dark',
      switchLabel: 'Theme: {current} (switch to {next})',
    },
    skipToContent: 'Skip to content',
    download: 'Download Ludork',
    home: {
      eyebrow: 'Ludork',
      description: 'Designed to turn your inspiration into a virtual world.',
      slogan: HOME_SLOGAN,
      imageAlt: 'The same RPG scene divided from top left to bottom right: the editor on the left and the running game on the right.',
      imageEditorLabel: 'Show editor view',
      imageGameLabel: 'Show game view',
      editorPlatforms: 'Editor platforms',
      gamePlatforms: 'Game platforms',
    },
    about: { title: 'About Ludork', description: 'About Ludork, a 2D RPG editor and native runtime. Find its source, licences, and project resources.', eyebrow: 'The project' },
    notices: { title: 'Ludork Licences and Third-Party Notices', description: 'Licences, attribution, and third-party notices for Ludork and its bundled components and assets.' },
    credits: { title: 'Ludork Icon Credits', description: 'Sources, attribution, and licence notices for platform and dependency icons used on the Ludork website.' },
    acknowledgements: { title: 'Acknowledgements' },
    footer: { description: FOOTER_DESCRIPTION, license: 'Zlib License', notices: 'Third-party notices', feedback: 'Feedback & issues', source: 'Source on GitHub', iconCredits: 'Icon credits' },
    docs: {
      title: 'Ludork Documentation',
      description: 'Learn to build 2D RPGs with Ludork: getting started, editor tools, Lua, Blueprints, native development, and plug-ins.',
      sections: 'Documentation sections',
      faq: 'FAQ',
      filterTitles: 'Filter by title',
      noMatchingTitles: 'No matching titles.',
      expandSidebar: 'Open document navigation',
      collapseSidebar: 'Close document navigation',
      selectDocument: 'Select a document from the sidebar',
      loading: 'Loading document',
      loadError: 'Unable to load this document.',
      retry: 'Try again',
      onThisPage: 'ON THIS PAGE',
      expandHeadings: 'Expand page headings',
      collapseHeadings: 'Collapse page headings',
      searchButton: 'Search docs',
      searchPlaceholder: 'Search documentation…',
      searchLoading: 'Loading search index…',
      searchError: 'Unable to load the search index.',
      searchEmpty: 'Type keywords to search across all pages and FAQs in this version.',
      searchNoResults: 'No matching documents found.',
      searchResultsCount: '{count} results',
      searchNavigateHint: 'Navigate',
      searchOpenHint: 'Open',
      searchCloseHint: 'Close',
      searchClear: 'Clear',
      copyCode: 'Copy code',
      copied: 'Copied',
      copyHeadingLink: 'Copy link to section',
      previousPage: 'Previous',
      nextPage: 'Next',
      breadcrumbs: 'Breadcrumb',
      pagination: 'Document pagination',
      zoomImage: 'Zoom image',
      closePreview: 'Close image preview',
    },
  },
  zh_CN: {
    navigation: { home: '首页', docs: '文档', about: '关于', repository: 'GitHub 仓库', label: '主导航' },
    version: '版本',
    developmentVersion: 'trunk（开发中）',
    language: '语言',
    theme: {
      system: '跟随系统',
      light: '浅色',
      dark: '深色',
      switchLabel: '主题：{current}（切换为{next}）',
    },
    skipToContent: '跳到主要内容',
    download: '下载 Ludork',
    home: {
      eyebrow: 'Ludork',
      description: '让想象中的世界，在你手中成形。',
      slogan: HOME_SLOGAN,
      imageAlt: '同一 RPG 场景沿左上至右下的斜线分隔：左侧为编辑器，右侧为游戏运行效果。',
      imageEditorLabel: '展示编辑器画面',
      imageGameLabel: '展示游戏画面',
      editorPlatforms: '编辑器支持的平台',
      gamePlatforms: '可以导出到的平台',
    },
    about: { title: '关于 Ludork', description: '了解 Ludork 2D RPG 编辑器与原生运行时，查看项目源码、许可证与反馈入口。', eyebrow: '项目简介' },
    notices: { title: 'Ludork 许可证与第三方声明', description: 'Ludork 及随附组件和资产的许可证、来源与第三方声明。' },
    credits: { title: 'Ludork 图标来源', description: 'Ludork 官网所使用的平台图标与依赖项目图标的来源、署名与许可说明。' },
    acknowledgements: { title: '致谢' },
    footer: { description: FOOTER_DESCRIPTION, license: 'Zlib 许可证', notices: '第三方声明', feedback: '问题与建议', source: 'GitHub 源码', iconCredits: '图标来源' },
    docs: {
      title: 'Ludork 文档',
      description: '从快速入门、编辑器、Lua、蓝图、原生开发到插件，用 Ludork 制作 2D RPG。',
      sections: '文档章节',
      faq: 'FAQ',
      filterTitles: '按标题筛选',
      noMatchingTitles: '没有匹配的标题。',
      expandSidebar: '打开文档目录',
      collapseSidebar: '关闭文档目录',
      selectDocument: '请在左侧选择一篇文档',
      loading: '正在加载文档',
      loadError: '这篇文档暂时无法加载。',
      retry: '再试一次',
      onThisPage: '本页目录',
      expandHeadings: '展开本页小标题',
      collapseHeadings: '收起本页小标题',
      searchButton: '搜索文档',
      searchPlaceholder: '搜索文档标题与正文…',
      searchLoading: '正在加载搜索索引…',
      searchError: '搜索索引暂时无法加载。',
      searchEmpty: '输入关键词，搜索当前版本的全部文档与 FAQ。',
      searchNoResults: '没有找到匹配的文档。',
      searchResultsCount: '共 {count} 条结果',
      searchNavigateHint: '选择',
      searchOpenHint: '打开',
      searchCloseHint: '关闭',
      searchClear: '清空',
      copyCode: '复制代码',
      copied: '已复制',
      copyHeadingLink: '复制本节链接',
      previousPage: '上一篇',
      nextPage: '下一篇',
      breadcrumbs: '面包屑导航',
      pagination: '文档翻页导航',
      zoomImage: '放大查看图片',
      closePreview: '关闭图片预览',
    },
  },
  fr_FR: {
    navigation: { home: 'Accueil', docs: 'Documentation', about: 'À propos', repository: 'Dépôt GitHub', label: 'Navigation principale' },
    version: 'Version',
    developmentVersion: 'trunk (développement)',
    language: 'Langue',
    theme: {
      system: 'Système',
      light: 'Clair',
      dark: 'Sombre',
      switchLabel: 'Thème : {current} (passer à {next})',
    },
    skipToContent: 'Aller au contenu',
    download: 'Télécharger Ludork',
    home: {
      eyebrow: 'Ludork',
      description: 'Conçu pour donner vie à votre inspiration dans un monde virtuel.',
      slogan: HOME_SLOGAN,
      imageAlt: 'Une même scène de RPG partagée en diagonale du coin supérieur gauche au coin inférieur droit : l’éditeur à gauche, le jeu en cours d’exécution à droite.',
      imageEditorLabel: 'Afficher la vue de l’éditeur',
      imageGameLabel: 'Afficher la vue du jeu',
      editorPlatforms: 'Plateformes de l’éditeur',
      gamePlatforms: 'Plateformes cibles du jeu',
    },
    about: { title: 'À propos de Ludork', description: 'Ludork, un éditeur de RPG 2D et son runtime natif : code source, licences et ressources du projet.', eyebrow: 'Le projet' },
    notices: { title: 'Licences Ludork et avis de tiers', description: 'Licences, attributions et avis de tiers de Ludork, des composants et des ressources qu’il embarque.' },
    credits: { title: 'Crédits des icônes Ludork', description: 'Sources, attributions et licences des icônes de plateformes et de dépendances utilisées sur le site Ludork.' },
    acknowledgements: { title: 'Remerciements' },
    footer: { description: FOOTER_DESCRIPTION, license: 'Licence Zlib', notices: 'Avis de tiers', feedback: 'Retours et problèmes', source: 'Code source sur GitHub', iconCredits: 'Crédits des icônes' },
    docs: {
      title: 'Documentation Ludork',
      description: 'Créez des RPG 2D avec Ludork : premiers pas, outils de l’éditeur, Lua, Blueprints, développement natif et extensions.',
      sections: 'Sections de la documentation',
      faq: 'FAQ',
      filterTitles: 'Filtrer par titre',
      noMatchingTitles: 'Aucun titre correspondant.',
      expandSidebar: 'Ouvrir le sommaire',
      collapseSidebar: 'Fermer le sommaire',
      selectDocument: 'Sélectionnez un document dans le sommaire',
      loading: 'Chargement du document',
      loadError: 'Impossible de charger ce document.',
      retry: 'Réessayer',
      onThisPage: 'SUR CETTE PAGE',
      expandHeadings: 'Déplier les titres de la page',
      collapseHeadings: 'Replier les titres de la page',
      searchButton: 'Rechercher',
      searchPlaceholder: 'Rechercher dans la documentation…',
      searchLoading: 'Chargement de l’index de recherche…',
      searchError: 'Impossible de charger l’index de recherche.',
      searchEmpty: 'Saisissez des mots-clés pour rechercher dans toutes les pages et FAQ de cette version.',
      searchNoResults: 'Aucun document correspondant.',
      searchResultsCount: '{count} résultats',
      searchNavigateHint: 'Naviguer',
      searchOpenHint: 'Ouvrir',
      searchCloseHint: 'Fermer',
      searchClear: 'Effacer',
      copyCode: 'Copier le code',
      copied: 'Copié',
      copyHeadingLink: 'Copier le lien vers cette section',
      previousPage: 'Précédent',
      nextPage: 'Suivant',
      breadcrumbs: 'Fil d’Ariane',
      pagination: 'Navigation entre les documents',
      zoomImage: 'Agrandir l’image',
      closePreview: 'Fermer l’aperçu de l’image',
    },
  },
} as const satisfies Record<LanguageKey, SiteMessages>
