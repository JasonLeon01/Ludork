const fs = require('node:fs');
const path = require('node:path');
const { setTimeout: delay } = require('node:timers/promises');

const templateAssets = [
  'game-source.tar.gz', 'game-source-ffmpeg.tar.gz',
  ...['windows-x64', 'macos-arm64'].flatMap(platform => ['game-standalone', 'game-standalone-ffmpeg'].map(name => `${name}-${platform}.tar.gz`)),
];

function validateReleaseTag(context) {
  const configuration = fs.readFileSync(path.join(__dirname, '../../versions.conf'), 'utf8');
  const version = /^EDITOR_VERSION=(\d+\.\d+\.\d+)\s*$/m.exec(configuration)?.[1];
  const release = /^refs\/tags\/(?<tag>v(?<version>\d+\.\d+\.\d+)(?<rc>-rc\.[1-9]\d*)?)$/.exec(context.ref)?.groups;
  if (!version || release?.version !== version) {
    throw new Error('Use v<EDITOR_VERSION> or v<EDITOR_VERSION>-rc.N with a positive RC number and the version from versions.conf.');
  }
  return { version, tag: release.tag, prerelease: release.rc !== undefined };
}

async function shouldRun({ github, context, core }, workflow, markerName) {
  if (context.eventName !== 'schedule') {
    core.setOutput('should_build', true);
    return true;
  }

  const defaultBranch = context.payload.repository.default_branch;
  if (context.ref !== `refs/heads/${defaultBranch}`) {
    throw new Error('Scheduled packages must run on the default branch.');
  }

  let latestPackage;
  for (let attempt = 1; ; attempt++) {
    try {
      latestPackage = await findLatestPackage(github, context, workflow, markerName, defaultBranch);
      break;
    } catch (error) {
      const retryable = !error.status || [404, 408, 429].includes(error.status) || error.status >= 500;
      if (!retryable || attempt >= 3) {
        core.warning(`Cannot verify the last successful package. Building anyway. ${error.message}`);
        core.setOutput('should_build', true);
        return true;
      }
      core.warning(`Refreshing package history after a failed lookup: ${error.message}`);
      await delay(1000 * attempt);
    }
  }

  if (latestPackage) {
    const { run } = latestPackage;
    core.info(`Latest successful default-branch package: ${run.head_sha} (run ${run.id}).`);
  } else {
    core.info('No previous successful default-branch package found.');
  }
  const build = !latestPackage || latestPackage.run.head_sha !== context.sha;
  core.setOutput('should_build', build);
  return build;
}

async function findLatestPackage(github, context, workflow, markerName, defaultBranch) {
  let latestPackage;
  for (let page = 1; ; page++) {
    const { data } = await github.rest.actions.listWorkflowRuns({
      ...context.repo,
      workflow_id: workflow,
      per_page: 100,
      page,
    });
    for (const run of data.workflow_runs) {
      if (run.id === context.runId || run.conclusion !== 'success'
          || run.head_branch !== defaultBranch
          || !['schedule', 'workflow_dispatch', 'push'].includes(run.event)) {
        continue;
      }

      let marker;
      for (let jobPage = 1; ; jobPage++) {
        const { data: jobs } = await github.rest.actions.listJobsForWorkflowRun({
          ...context.repo,
          run_id: run.id,
          filter: 'latest',
          per_page: 100,
          page: jobPage,
        });
        marker = jobs.jobs.find(job => job.name === `${markerName} (${run.head_sha})` && job.conclusion === 'success');
        if (marker || jobs.jobs.length < 100) break;
      }
      if (!marker) continue;
      const completedAt = Date.parse(marker.completed_at);
      if (!Number.isFinite(completedAt)) {
        throw new Error(`Successful package marker has no completion timestamp (run ${run.id}).`);
      }
      if (!latestPackage || completedAt > latestPackage.completedAt
          || (completedAt === latestPackage.completedAt && run.id > latestPackage.run.id)) {
        latestPackage = { run, completedAt };
      }
    }
    if (data.workflow_runs.length < 100) break;
  }

  return latestPackage;
}

async function publishRelease({ github, context, core }, assetDirectory) {
  if (context.eventName !== 'push' || !context.ref.startsWith('refs/tags/v')) {
    throw new Error('Draft releases require a push of a v-prefixed tag.');
  }
  const { version, tag, prerelease } = validateReleaseTag(context);

  const entries = fs.readdirSync(assetDirectory, { withFileTypes: true });
  const buildToolsAssets = new Map(['windows-x64', 'macos-arm64'].map(platform => [
    `Ludork-BuildTools-${platform}.tar.gz`, `Ludork-BuildTools-${version}-${platform}.tar.gz`,
  ]));
  const previews = fs.readdirSync(path.join(__dirname, '../../Editor/Assets/GameTemplates'), { withFileTypes: true })
    .filter(entry => entry.isFile() && entry.name.toLowerCase().endsWith('.png'))
    .map(entry => path.parse(entry.name).name);
  if (!previews.includes('EMPTY') || previews.some(name => !/^[a-z0-9_-]+$/i.test(name))
      || new Set(previews.map(name => name.toLowerCase())).size !== previews.length) {
    throw new Error('Game template preview identifiers must be unique and include EMPTY.');
  }
  const expected = new Set([
    ...previews.filter(name => name !== 'EMPTY').map(name => `GT_${name.toUpperCase()}.tar.gz`),
    `Ludork-${version}-windows-x64.msi`, `Ludork-${version}-windows-x64.exe`,
    `Ludork-${version}-macos-arm64.dmg`, ...templateAssets, ...buildToolsAssets.keys(),
  ]);
  if (entries.length !== expected.size || entries.some(entry => !entry.isFile() || !expected.has(entry.name))) {
    throw new Error('Release assets must contain the installers, six project bases, all game template overlays and both BuildTools archives.');
  }
  const assets = entries.map(entry => {
    const filename = path.join(assetDirectory, entry.name);
    const size = fs.statSync(filename).size;
    if (size === 0) throw new Error(`Release asset is empty: ${entry.name}`);
    fs.accessSync(filename, fs.constants.R_OK);
    const name = buildToolsAssets.get(entry.name) ?? entry.name;
    return { name, filename, size };
  });

  let release;
  for (let page = 1; ; page++) {
    const { data } = await github.rest.repos.listReleases({
      ...context.repo, per_page: 100, page,
    });
    release = data.find(item => item.tag_name === tag);
    if (release || data.length < 100) break;
  }
  if (release && !release.draft) {
    throw new Error(`Release ${tag} is already published; refusing to modify it.`);
  }
  if (!release) {
    const { data } = await github.rest.repos.createRelease({
      ...context.repo,
      tag_name: tag,
      target_commitish: context.sha,
      name: tag,
      draft: true,
      prerelease,
      generate_release_notes: true,
    });
    release = data;
  }

  const ensureDraft = async () => {
    const { data } = await github.rest.repos.getRelease({
      ...context.repo, release_id: release.id,
    });
    if (!data.draft) throw new Error(`Release ${tag} was published; refusing to modify it.`);
  };
  const previousAssets = await github.paginate(github.rest.repos.listReleaseAssets, {
    ...context.repo, release_id: release.id, per_page: 100,
  });
  for (const asset of previousAssets) {
    if (!assets.some(current => current.name === asset.name)
        && !/^game-template-[a-z0-9_-]+\.zip$/.test(asset.name)
        && !/^GT_[A-Z0-9_-]+\.tar\.gz$/.test(asset.name)
        && !/^game-(?:source|standalone)(?:-ffmpeg)?(?:-(?:windows-x64|macos-arm64))?\.(?:zip|tar\.gz)$/.test(asset.name)
        && !/^Ludork-.+-(windows-x64\.(?:msi|exe)|macos-arm64\.dmg)$/.test(asset.name)
        && !/^Ludork-BuildTools-\d+\.\d+\.\d+-(?:windows-x64|macos-arm64)\.tar\.gz$/.test(asset.name)
        && !/^LudorkServer-(?:[0-9a-f]{40}|\d+\.\d+\.\d+)\.tar\.gz$/.test(asset.name)
        && !/^LudorkServer-source-(?:[0-9a-f]{40}|\d+\.\d+\.\d+)\.(?:zip|tar\.gz)$/.test(asset.name)) continue;
    await ensureDraft();
    await github.rest.repos.deleteReleaseAsset({ ...context.repo, asset_id: asset.id });
  }
  for (const asset of assets) {
    await ensureDraft();
    await github.rest.repos.uploadReleaseAsset({
      ...context.repo,
      release_id: release.id,
      name: asset.name,
      headers: {
        'content-type': asset.name.endsWith('.tar.gz') ? 'application/gzip'
          : asset.name.endsWith('.msi') ? 'application/x-msi'
          : asset.name.endsWith('.exe') ? 'application/vnd.microsoft.portable-executable'
          : 'application/x-apple-diskimage',
        'content-length': asset.size,
      },
      data: fs.createReadStream(asset.filename),
    });
  }
  core.info(`Draft release ready: ${release.html_url}`);
}

module.exports = { shouldRun, publishRelease, validateReleaseTag };
