// The page owns the hashed filename so a cached entry always loads its matching runtime.
(() => {
  const entry = document.currentScript;
  const runtime = document.createElement('script');
  runtime.src = entry.dataset.runtime;
  runtime.onerror = entry.onerror;
  document.body.appendChild(runtime);
})();
