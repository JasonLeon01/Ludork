interface PageControlsProps {
  label: string;
  page: number;
  loading: boolean;
  next: string | null;
  onNext: (cursor: string) => void;
  onPrevious: () => void;
}

export function PageControls({ label, page, loading, next, onNext, onPrevious }: PageControlsProps) {
  if (!next && page === 1) return null;
  return <nav aria-label={label} className="page-controls">
    <button type="button" className="btn-ghost btn-xs" disabled={loading || page === 1}
      onClick={onPrevious} aria-label={'Previous ' + label}>Previous</button>
    <span className="tabular">Page {page}</span>
    <button type="button" className="btn-ghost btn-xs" disabled={loading || !next}
      onClick={() => { if (next) onNext(next); }} aria-label={'Next ' + label}>Next</button>
  </nav>;
}
