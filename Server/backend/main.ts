import { loadConfig, dataPath, listenAddress } from './config.ts';
import { createApplication } from './application.ts';
import { acquireInstanceLock } from './instance-lock.ts';
import { createServer } from 'node:http';

let releaseLock: (() => Promise<void>) | undefined;

try {
  const config = await loadConfig();
  const { gamePort } = config;
  const release = await acquireInstanceLock(dataPath);
  releaseLock = release;
  const { app, attach, close } = await createApplication(config, dataPath);
  const server = createServer(app);
  attach(server);
  server.requestTimeout = 15_000;
  server.headersTimeout = 10_000;
  let stopping = false;
  const stop = (): void => {
    if (stopping) return;
    stopping = true;
    const closed = close();
    const timeout = setTimeout(() => server.closeAllConnections(), 10_000);
    timeout.unref();
    server.close(() => {
      clearTimeout(timeout);
      void closed.then(release).finally(() => process.exit(process.exitCode ?? 0));
    });
  };
  process.on('SIGINT', stop);
  process.on('SIGTERM', stop);
  process.on('message', message => { if (message === 'shutdown') stop(); });
  process.on('disconnect', stop);
  server.once('error', (error: NodeJS.ErrnoException) => {
    console.error(error.code === 'EADDRINUSE' ? `Port ${gamePort} is already in use.` : `The backend could not listen on port ${gamePort}.`);
    process.exitCode = 1;
    stop();
  });
  server.once('listening', () => {
    console.log(`LudorkServer backend listening on http://${listenAddress}:${gamePort}`);
    process.send?.('ready');
  });
  server.listen(gamePort, listenAddress);
} catch (error) {
  await releaseLock?.();
  console.error(error instanceof Error ? error.message.replaceAll(/(?:[A-Za-z]:)?[^\s]*project\.json/g, 'project configuration') : 'Could not start LudorkServer.');
  process.exitCode = 1;
}
