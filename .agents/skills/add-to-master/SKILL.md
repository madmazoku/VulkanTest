---
name: add-to-master
description: "Publish reviewed VulkanTest changes through an AI-numbered branch and GitHub PR into master, wait for required CI, merge without bypassing protection, preserve the branch and synchronize local master. Use when the user asks to publish or merge current changes to master; ordinary edits and release tags are separate operations."
---

# Add to Master — VulkanTest

Adapted from media_mcp's add-to-master. Read [the documentation index](../../../docs/README.md),
[development rules](../../../docs/development.md) and [GitHub policy](../../../docs/github.md).
Operate only within the user's authorized publish scope; preserve unrelated changes.

## Prepare the exact change

1. Confirm root, origin, current branch, worktree and GitHub CLI authentication. Inspect tracked,
   staged and untracked changes. Never use a broad add to hide unrelated changes.
2. Fetch origin/master. Choose the next unused AI-N by examining local/remote branches, PR history,
   commit subjects and CHANGELOG. Reuse an existing PR only when it is the same task, never a stale title.
3. Derive metadata from this diff: branch AI-N-short-slug, commit and PR title AI-N: concise result;
   PR body explains problem/result, relevant changes, tests and limitations. Keep slug shorter than title.
4. Default task version is 0.N.0 unless the user explicitly chooses another. Update VERSION and
   CHANGELOG; CMake and Android derive their versions. Validate with tools/version.py.
5. Update the code reference and affected guides in the same change. Update README navigation and
   docs index when needed; do not duplicate the entire documentation in README.
6. Run tools/format-code.ps1 -Check, tools/check_project.py, Python unit tests, desktop build/CTest
   and Android Debug build. Changes to packaging/signing also require the corresponding Release build.
   Never commit/push/open a PR with failing or unverified applicable local tests.

## Publish a feature branch

1. Start the branch from current master. Do not discard/reset/stash user changes without authorization;
   if switching would overwrite work, preserve it and explain the concrete conflict.
2. Stage explicit reviewed paths. Inspect git diff --cached, --name-status and --check, including submodules.
   Never stage signing/, credentials, generated builds, logs or unrelated files.
3. Commit, push the branch and set its upstream. Reuse a PR for this task or create one with base master.
   Use --body-file for a multiline body; do not reconstruct bodies through shell interpolation.

## Keep master current and wait for checks

1. Fetch origin/master and ensure it is an ancestor of the actual PR head:
   python tools/check_master.py --head <HEAD_SHA>.
2. If stale, merge origin/master **into the feature branch**, resolve scoped conflicts, update docs if needed,
   rerun affected local checks and push. This local update merge is allowed; local merging into master is not.
3. Wait for the current head's Required checks and all required checks to succeed. A prior head's success
   is insufficient. Do not treat skipped, cancelled or failing jobs as a successful full check.
4. Re-fetch and verify ancestry/head before merging. If master moved, repeat the update/check cycle.
   Do not retry indefinitely when concurrent master changes prevent convergence; report the current blocker.

## Merge and synchronize

- Merge through GitHub only: gh pr merge <PR> --merge --match-head-commit <CHECKED_HEAD_SHA>.
- Never use --admin, weaken protections, bypass CI, squash/rebase the PR, or pass --delete-branch.
- If checks, conflicts or permissions block merge, keep the PR/branch and report the actual reason.
- Switch to master and git pull --ff-only origin master. Verify merged PR, expected master commit,
  preserved remote feature branch and untouched unrelated work. Report branch, commit, PR link and checks.
- There is no integration/release branch. Creating or pushing a release tag requires separate user authorization.

## First-commit exception

An unborn repository has no master commit to branch from. A separately authorized bootstrap commit/push
creates the initial master directly; do not invent a PR from an empty base. Protect master only after its
first successful CI using out/configure-github.py. Preparation of files alone does not authorize commit/push.
