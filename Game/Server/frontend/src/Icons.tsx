import type { ReactNode } from 'react';

interface IconProps {
  size?: number;
  className?: string;
}

function Icon({ size = 16, viewBox = '0 0 24 24', className, children }: {
  size?: number;
  viewBox?: string;
  className?: string;
  children: ReactNode;
}) {
  return <span aria-hidden className={`icon ${className ?? ''}`.trim()} style={{ width: size, height: size }}>
    <svg viewBox={viewBox} width={size} height={size} fill="none" stroke="currentColor" strokeWidth={1.75} strokeLinecap="round" strokeLinejoin="round">
      {children}
    </svg>
  </span>;
}

export function BrandMark({ size = 28 }: { size?: number }) {
  return <span aria-hidden className="brand-mark" style={{ width: size, height: size }}>
    <svg viewBox="0 0 32 32" width={size} height={size} fill="none">
      <defs>
        <linearGradient id="ludork-mark-bg" x1="0" y1="0" x2="32" y2="32" gradientUnits="userSpaceOnUse">
          <stop offset="0%" stopColor="#0a84ff" />
          <stop offset="100%" stopColor="#0055d4" />
        </linearGradient>
      </defs>
      <rect width="32" height="32" rx="8.5" fill="url(#ludork-mark-bg)" />
      <path d="M11 8.75v12.75a1.75 1.75 0 0 0 1.75 1.75H21.5" stroke="#ffffff" strokeWidth="3" strokeLinecap="round" strokeLinejoin="round" />
      <circle cx="21.25" cy="11.25" r="2.25" fill="#ffffff" fillOpacity="0.92" />
    </svg>
  </span>;
}

export function SearchIcon(props: IconProps) {
  return <Icon {...props}><circle cx="11" cy="11" r="7" /><path d="m20 20-3.8-3.8" /></Icon>;
}

export function ClearIcon(props: IconProps) {
  return <Icon {...props}><circle cx="12" cy="12" r="9" /><path d="m9.5 9.5 5 5m0-5-5 5" /></Icon>;
}

export function RefreshIcon(props: IconProps) {
  return <Icon {...props}><path d="M20 12a8 8 0 1 1-2.34-5.66L20 8.5" /><path d="M20 4v4.5h-4.5" /></Icon>;
}

export function FileIcon(props: IconProps) {
  return <Icon {...props}><path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8Z" /><path d="M14 3v5h5" /></Icon>;
}

export function FolderIcon(props: IconProps) {
  return <Icon {...props}><path d="M3 7a2 2 0 0 1 2-2h4.6a2 2 0 0 1 1.4.58l1.42 1.42a2 2 0 0 0 1.41.58H19a2 2 0 0 1 2 2V17a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2Z" /></Icon>;
}

export function ChevronRightIcon(props: IconProps) {
  return <Icon {...props}><path d="m9 6 6 6-6 6" /></Icon>;
}

export function ChevronDownIcon(props: IconProps) {
  return <Icon {...props}><path d="m6 9 6 6 6-6" /></Icon>;
}

export function KeyIcon(props: IconProps) {
  return <Icon {...props}><circle cx="8" cy="14.5" r="4" /><path d="m10.85 11.65 8.15-8.15M16.5 6l2.5 2.5M14 8.5l2 2" /></Icon>;
}

export function LockIcon(props: IconProps) {
  return <Icon {...props}><rect x="4" y="11" width="16" height="10" rx="2.5" /><path d="M8 11V7.5a4 4 0 0 1 8 0V11" /></Icon>;
}

export function EyeIcon(props: IconProps) {
  return <Icon {...props}><path d="M2.5 12s3.5-6.5 9.5-6.5S21.5 12 21.5 12s-3.5 6.5-9.5 6.5S2.5 12 2.5 12Z" /><circle cx="12" cy="12" r="2.75" /></Icon>;
}

export function EyeOffIcon(props: IconProps) {
  return <Icon {...props}><path d="M3 3l18 18" /><path d="M10.6 10.6a2.75 2.75 0 0 0 3.8 3.8" /><path d="M6.7 6.7C4.2 8.4 2.5 12 2.5 12s3.5 6.5 9.5 6.5c1.7 0 3.2-.45 4.5-1.2" /><path d="M9.9 5.7A10.1 10.1 0 0 1 12 5.5c6 0 9.5 6.5 9.5 6.5a16.8 16.8 0 0 1-2.6 3.5" /></Icon>;
}

export function CopyIcon(props: IconProps) {
  return <Icon {...props}><rect x="9" y="9" width="11" height="11" rx="2" /><path d="M6 15H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h8a2 2 0 0 1 2 2v1" /></Icon>;
}

export function CheckIcon(props: IconProps) {
  return <Icon {...props}><path d="m5 12.5 4.5 4.5L19 7.5" /></Icon>;
}

export function SunIcon(props: IconProps) {
  return <Icon {...props}><circle cx="12" cy="12" r="4" /><path d="M12 2.5v2M12 19.5v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2.5 12h2M19.5 12h2M4.93 19.07l1.41-1.41M17.66 6.34l1.41-1.41" /></Icon>;
}

export function MoonIcon(props: IconProps) {
  return <Icon {...props}><path d="M20.5 14.5A8.5 8.5 0 1 1 9.5 3.5a6.5 6.5 0 0 0 11 11Z" /></Icon>;
}

export function MonitorIcon(props: IconProps) {
  return <Icon {...props}><rect x="3" y="4" width="18" height="12" rx="2.5" /><path d="M8 20h8M12 16v4" /></Icon>;
}

export function LogOutIcon(props: IconProps) {
  return <Icon {...props}><path d="M10 17l5-5-5-5M15 12H3" /><path d="M15 4h4a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2h-4" /></Icon>;
}

export function AlertIcon(props: IconProps) {
  return <Icon {...props}><circle cx="12" cy="12" r="9.5" /><path d="M12 7.5v5.5M12 16.25h.01" /></Icon>;
}

export function ExpandAllIcon(props: IconProps) {
  return <Icon {...props}><path d="m7 9 5-5 5 5M7 15l5 5 5-5" /></Icon>;
}

export function CollapseAllIcon(props: IconProps) {
  return <Icon {...props}><path d="m7 5 5 5 5-5M7 19l5-5 5 5" /></Icon>;
}

export function CodeIcon(props: IconProps) {
  return <Icon {...props}><path d="m8.5 8-4.5 4 4.5 4M15.5 8l4.5 4-4.5 4M13.5 5.5l-3 13" /></Icon>;
}

export function TreeIcon(props: IconProps) {
  return <Icon {...props}><path d="M5 5h6M5 12h4M13 12h6M5 19h4M13 19h6M7 5v14" /></Icon>;
}

export function DownloadIcon(props: IconProps) {
  return <Icon {...props}><path d="M12 4v11m0 0-4-4m4 4 4-4M4 18.5h16" /></Icon>;
}

export function SortIcon(props: IconProps) {
  return <Icon {...props}><path d="M4 7h12M4 12h8M4 17h5M17 7v11m0 0-3-3m3 3 3-3" /></Icon>;
}

export function ArrowRightIcon(props: IconProps) {
  return <Icon {...props}><path d="M5 12h14m-5-5 5 5-5 5" /></Icon>;
}
