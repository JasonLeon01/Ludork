import express from 'express';
import type { ErrorRequestHandler, Request, Response } from 'express';
import type { Server } from 'node:http';
import { allowLocalRequest, hostName, localProject, projectHosts, projectsPath, runtimeLimits } from './config.ts';
import type { ServerConfig } from './config.ts';
import { Authentication } from './authentication.ts';
import { ApiError } from './errors.ts';
import { identifier } from './identity.ts';
import { jsonObject, parseJson } from './json.ts';
import { Storage } from './storage.ts';
import type { WireValue } from './wire.ts';
import { LuaServices } from './lua-services.ts';
import { NetServer } from './net-server.ts';

function send(response: Response, value: unknown): void { response.json(value); }
function body(request: Request): Record<string, unknown> {
  if (!request.is('application/json') || typeof request.body !== 'string') throw new ApiError(400, 'InvalidArgument', 'Content-Type application/json and a JSON body are required.');
  return jsonObject(parseJson(request.body));
}
function adminMutation(request: Request): void {
  if (request.get('X-Ludork-Admin') !== '1') throw new ApiError(403, 'AuthenticationFailed', 'The management request header is required.');
}

export async function createApplication(config: ServerConfig, dataDirectory: string, projectsDirectory = projectsPath): Promise<{ app: express.Express; attach: (server: Server) => void; close: () => Promise<void> }> {
  const app = express();
  const cache = Object.fromEntries(Object.entries(config.projects).map(([project, settings]) =>
    [project, runtimeLimits(settings.runtime).cacheMiB]));
  const storage = new Storage(dataDirectory, cache);
  const auth = new Authentication();
  const net = new NetServer(config, auth, new LuaServices(storage), projectsDirectory);
  try { await storage.recover(Object.keys(config.projects)); await net.start(); }
  catch (error) { auth.close(); await net.close(); await storage.close(); throw error; }
  app.disable('x-powered-by'); app.disable('etag'); app.set('case sensitive routing', true);
  app.use((request, response, next) => {
    if (!allowLocalRequest(request.headers, 6666)) throw new ApiError(403, 'AuthenticationFailed', 'Only local requests are permitted.');
    response.set({ 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff', 'Referrer-Policy': 'no-referrer' }); next();
  });
  const hostProjects = projectHosts(config);
  app.use((request, _response, next) => {
    const project = hostProjects.get(hostName(request.headers.host));
    if (project !== undefined && /^\/api\/v1(?:[/?]|$)/.test(request.url)) request.url = `/${encodeURIComponent(project)}${request.url}`;
    next();
  });
  app.use(express.text({ type: 'application/json', limit: '1mb' }));
  const router = express.Router({ mergeParams: true, caseSensitive: true });
  app.use('/:project/api/v1', (request, _response, next) => {
    if (!Object.hasOwn(config.projects, String(request.params.project))) throw new ApiError(404, 'InvalidArgument', 'The project does not exist.');
    next();
  }, router);
  const projectName = (request: Request): string => String(request.params.project);
  const accountName = (request: Request): string => identifier(request.params.account, 'Account');
  const categoryName = (request: Request): string => identifier(request.params.category, 'Category');

  function page(request: Request) {
    const { after, limit, q } = request.query;
    if (limit !== undefined && (typeof limit !== 'string' || !/^(?:[1-9]\d?|100)$/.test(limit))) {
      throw new ApiError(400, 'InvalidArgument', 'Page size must be from 1 through 100.');
    }
    if (q !== undefined && (typeof q !== 'string' || q.length > 128)) {
      throw new ApiError(400, 'InvalidArgument', 'Invalid page filter.');
    }
    return { after: after === undefined ? undefined : identifier(after, 'Cursor'), limit: Number(limit ?? 50), query: q };
  }

  router.get('/health', (request, response) => {
    if (!localProject) response.set('Access-Control-Allow-Origin', '*');
    send(response, { service: 'LudorkServer', project: projectName(request) });
  });
  router.post('/admin/login', async (request, response) => {
    adminMutation(request);
    const project = projectName(request);
    const payload = body(request);
    const session = await auth.login(project, config.projects[project], payload.key, payload.password);
    response.cookie(auth.cookieName(project), session, auth.cookieOptions(project));
    send(response, { project });
  });
  router.use('/admin', (request, _response, next) => { auth.verifySession(request, projectName(request)); next(); });
  router.get('/admin/session', (request, response) => send(response, { project: projectName(request) }));
  router.post('/admin/logout', (request, response) => {
    adminMutation(request);
    const project = projectName(request);
    auth.logout(request, project);
    response.clearCookie(auth.cookieName(project), { httpOnly: true, sameSite: 'strict', path: auth.cookieOptions(project).path });
    send(response, {});
  });
  router.get('/admin/status', async (request, response) => {
    const project = projectName(request);
    const projectConfig = config.projects[project];
    const runtime = net.projectStatus(project);
    const summary = await storage.summarizeProject(project);
    send(response, {
      project,
      localMode: Boolean(localProject),
      uptimeSeconds: runtime.uptimeSeconds,
      lua: runtime.lua,
      network: { onlineSessions: runtime.onlineSessions, boundSessions: runtime.boundSessions, sendFailures: runtime.sendFailures },
      policy: { hosts: projectConfig.hosts ?? [], trustedProxyCount: projectConfig.trustedProxies?.length ?? 0 },
      storage: summary
    });
  });
  router.get('/admin/accounts', async (request, response) => {
    const project = projectName(request);
    const categoryQuery = typeof request.query.category === 'string' && request.query.category.length > 0
      ? identifier(request.query.category, 'Category')
      : undefined;
    const { names, nextCursor } = await storage.pageAccounts(project, {
      ...page(request), category: categoryQuery, descending: request.query.order === 'desc'
    });
    send(response, { accounts: names, nextCursor });
  });
  router.get('/admin/accounts/:account/categories', async (request, response) => {
    const { names, nextCursor } = await storage.categories(projectName(request), accountName(request), page(request));
    send(response, { categories: names, nextCursor });
  });
  router.get('/admin/accounts/:account/categories/:category', async (request, response) => {
    const field = request.query.field === undefined ? undefined : identifier(request.query.field, 'Field');
    const document = await storage.readCategory(projectName(request), accountName(request), categoryName(request), { ...page(request), field });
    if (document === null) throw new ApiError(404, 'InvalidArgument', 'The category does not exist.');
    send(response, document);
  });
  router.get('/admin/search', async (request, response) => {
    const project = projectName(request);
    const textParam = (name: string, maxLength: number): string | undefined => {
      const raw = request.query[name];
      if (raw === undefined || raw === '') return undefined;
      if (typeof raw !== 'string' || raw.length > maxLength) throw new ApiError(400, 'InvalidArgument', `The ${name} query parameter is invalid.`);
      return raw;
    };
    const typeParam = textParam('type', 16);
    const allowedTypes = new Set<WireValue[0]>(['nil', 'bool', 'int', 'float', 'string', 'table']);
    if (typeParam !== undefined && !allowedTypes.has(typeParam as WireValue[0])) {
      throw new ApiError(400, 'InvalidArgument', 'The value type filter is invalid.');
    }
    const rawLimit = textParam('limit', 8);
    let limit = 50;
    if (rawLimit !== undefined) {
      if (!/^[1-9]\d*$/.test(rawLimit)) throw new ApiError(400, 'InvalidArgument', 'The limit parameter must be a positive integer.');
      limit = Number(rawLimit);
      if (!Number.isSafeInteger(limit) || limit < 1 || limit > 200) throw new ApiError(400, 'InvalidArgument', 'The limit parameter must be between 1 and 200.');
    }
    const result = await storage.search(project, {
      query: textParam('q', 128),
      account: textParam('account', 64),
      category: textParam('category', 64),
      field: textParam('field', 128),
      valueType: typeParam as WireValue[0] | undefined,
      limit
    });
    send(response, result);
  });

  app.use(() => { throw new ApiError(404, 'InvalidArgument', 'The endpoint does not exist.'); });
  const errors: ErrorRequestHandler = (error: unknown, _request, response, _next) => {
    if (response.headersSent) return;
    let failure = error instanceof ApiError ? error : new ApiError(500, 'ServerFailure', 'The server could not complete the request.');
    if (!(error instanceof ApiError) && (error instanceof URIError || (error && typeof error === 'object' && 'status' in error && [400, 413, 415].includes(Number(error.status))))) failure = new ApiError(400, 'InvalidArgument', 'The request encoding is invalid or the body exceeds 1 MiB.');
    response.status(failure.status);
    if (failure.retryAfterSeconds !== undefined) response.set('Retry-After', String(failure.retryAfterSeconds));
    send(response, { code: failure.code, message: failure.message, ...(failure.retryAfterSeconds === undefined ? {} : { retryAfterSeconds: failure.retryAfterSeconds }) });
  };
  app.use(errors);
  return { app, attach: server => net.attach(server), close: async () => { auth.close(); await net.close(); await storage.close(); } };
}
