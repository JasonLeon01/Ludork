import { useState } from 'react';
import type { FormEvent } from 'react';
import { requestJson } from './api.ts';
import type { ProjectSession } from './api.ts';
import { AlertIcon, BrandMark, EyeIcon, EyeOffIcon, KeyIcon, LockIcon } from './Icons.tsx';

export function Login({ initialError, onSignedIn }: { initialError: string; onSignedIn: (session: ProjectSession) => void }) {
  const [error, setError] = useState(initialError);
  const [busy, setBusy] = useState(false);
  const [showKey, setShowKey] = useState(false);
  const [showPassword, setShowPassword] = useState(false);
  const local = document.documentElement.hasAttribute('data-local');

  async function submit(event: FormEvent<HTMLFormElement>) {
    event.preventDefault();
    const form = event.currentTarget;
    const values = new FormData(form);
    setBusy(true); setError('');
    try {
      const session = await requestJson<ProjectSession>('/login', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ key: values.get('key'), password: values.get('password') })
      });
      form.reset();
      onSignedIn(session);
    } catch (reason) {
      setError(reason instanceof Error ? reason.message : 'Could not sign in.');
    } finally {
      setBusy(false);
    }
  }

  return <main className="login-wrap">
    <section className="login-card" aria-labelledby="login-heading">
      <div className="login-head">
        <BrandMark size={48} />
        <p className="eyebrow">READ-ONLY MANAGEMENT</p>
        <h1 id="login-heading">Sign in to Ludork Server</h1>
        <p className="login-subtitle">
          {local
            ? 'Local test server is active on loopback. Submit with empty fields to inspect project data.'
            : 'Enter the project key and management password configured during deployment.'}
        </p>
      </div>
      {local && <div className="info-banner" role="note">Local development mode · Empty credentials accepted</div>}
      <form className="login-form" onSubmit={event => void submit(event)}>
        <div className="field-group">
          <label htmlFor="project-key">Project key</label>
          <div className="input-well">
            <KeyIcon size={16} className="input-lead" />
            <input
              id="project-key"
              name="key"
              type={showKey ? 'text' : 'password'}
              placeholder={local ? 'Leave empty for local server' : 'Enter project key'}
              autoComplete="off"
              required={!local}
              disabled={busy}
              autoFocus
            />
            <button
              type="button"
              className="input-action"
              onClick={() => setShowKey(value => !value)}
              aria-label={showKey ? 'Hide project key' : 'Show project key'}
              disabled={busy}
            >
              {showKey ? <EyeOffIcon size={16} /> : <EyeIcon size={16} />}
            </button>
          </div>
        </div>

        <div className="field-group">
          <label htmlFor="project-password">Management password</label>
          <div className="input-well">
            <LockIcon size={16} className="input-lead" />
            <input
              id="project-password"
              name="password"
              type={showPassword ? 'text' : 'password'}
              placeholder={local ? 'Leave empty for local server' : 'Enter management password'}
              autoComplete="current-password"
              required={!local}
              disabled={busy}
            />
            <button
              type="button"
              className="input-action"
              onClick={() => setShowPassword(value => !value)}
              aria-label={showPassword ? 'Hide management password' : 'Show management password'}
              disabled={busy}
            >
              {showPassword ? <EyeOffIcon size={16} /> : <EyeIcon size={16} />}
            </button>
          </div>
        </div>

        {error && <div role="alert" className="alert-banner"><AlertIcon size={16} /><span>{error}</span></div>}
        <button className="btn-primary login-submit" disabled={busy} type="submit">
          {busy ? 'Signing in…' : 'Sign in'}
        </button>
      </form>
      <p className="login-note">Sessions stay scoped to this project and expire after 8 hours or on server restart.</p>
    </section>
  </main>;
}
