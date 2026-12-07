import { useCallback, useEffect, useState } from 'react';

export type ThemePreference = 'system' | 'light' | 'dark';

const STORAGE_KEY = 'ludork-server-theme';

function isPreference(value: string | null): value is ThemePreference {
  return value === 'system' || value === 'light' || value === 'dark';
}

function readPreference(): ThemePreference {
  try {
    const saved = window.localStorage.getItem(STORAGE_KEY);
    return isPreference(saved) ? saved : 'system';
  } catch {
    return 'system';
  }
}

function writePreference(preference: ThemePreference): void {
  try {
    if (preference === 'system') window.localStorage.removeItem(STORAGE_KEY);
    else window.localStorage.setItem(STORAGE_KEY, preference);
  } catch { /* Ignore storage restrictions in private contexts. */ }
}

function applyTheme(preference: ThemePreference): void {
  const root = document.documentElement;
  if (preference === 'system') root.removeAttribute('data-theme');
  else root.dataset.theme = preference;
}

export function useThemePreference() {
  const [preference, setPreferenceState] = useState<ThemePreference>(() => readPreference());

  useEffect(() => {
    applyTheme(preference);
  }, [preference]);

  useEffect(() => {
    const sync = (event: StorageEvent) => {
      if (event.key !== null && event.key !== STORAGE_KEY) return;
      const next = readPreference();
      applyTheme(next);
      setPreferenceState(next);
    };
    window.addEventListener('storage', sync);
    return () => window.removeEventListener('storage', sync);
  }, []);

  const cycle = useCallback(() => {
    setPreferenceState(current => {
      const next: ThemePreference = current === 'system' ? 'light' : current === 'light' ? 'dark' : 'system';
      writePreference(next);
      applyTheme(next);
      return next;
    });
  }, []);

  return { preference, cycle };
}
