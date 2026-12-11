# Git push handoff — Mosaic on Kuro-chan (Windows)

Quick guide for the next agent. Verified workflow used from `X:\mosaic`.

## Repo and executable

- Working tree: `X:\mosaic`
- Branch: `main`
- Remote: `origin https://github.com/f-cero/mosaic.git`
- Git is not on PowerShell PATH. Call it explicitly:
  `C:\Program Files\Git\cmd\git.exe`
- Git author identity is not configured globally or locally. Set it **per process** with temporary environment variables; do not change user/global Git config.

## Normal flow (PowerShell)

```powershell
$git = 'C:\Program Files\Git\cmd\git.exe'
Set-Location X:\mosaic
$env:GIT_AUTHOR_NAME = 'f-cero'
$env:GIT_AUTHOR_EMAIL = 'f-cero@users.noreply.github.com'
$env:GIT_COMMITTER_NAME = 'f-cero'
$env:GIT_COMMITTER_EMAIL = 'f-cero@users.noreply.github.com'

& $git status --short
# Stage ONLY the intended paths; do not use `git add .`.
& $git add path/to/file1 path/to/file2
& $git diff --cached --stat
& $git commit -m 'imperative, specific summary'
& $git fetch origin
& $git rebase origin/main
& $git push origin main
```

`GIT_AUTHOR_*` and `GIT_COMMITTER_*` are temporary for this PowerShell process. The Git author is the repository owner `f-cero`; no persistent identity config is necessary.

## If a concurrent agent advanced origin/main

1. **Commit first.** `git pull --rebase` refuses to start with staged/unstaged changes. Do not discard anyone's work.
2. If local changes are unrelated to the commit, stash only the exact paths, pull/rebase, then pop and resolve carefully. Better: commit the intended change before rebasing whenever possible.
3. With the temporary identity variables still set:

```powershell
& $git fetch origin
& $git rebase origin/main
& $git push origin main
```

If rebase says it cannot auto-detect the email, the identity variables were not set in that shell/process. Set all four variables above, then continue/retry. Do not amend author identity globally.

## Authentication

The remote is HTTPS. On this machine, `git push origin main` succeeded without placing a token in the command; Git's configured/cached credential mechanism supplied authentication. **Never print, paste, or commit a PAT.** If push fails with an auth error, use the approved Git Credential Manager / GitHub login flow; do not embed a secret in the remote URL or shell history.

## Important gotchas observed

- Native Git progress often appears on stderr; PowerShell can label successful Git output as an error record. Check the actual final status/remote log, not the color of the message.
- A push rejection with “non-fast-forward” means the remote advanced: fetch, rebase with the temporary identity set, then push. Do not force-push.
- Ninja may skip rebuild after `Copy-Item` because it preserves timestamps; touch the restored source file before rebuilding.
- Avoid accidentally staging generated `build/`, scratch PNGs, temp debug files, or `tools/mcp/__pycache__/`.

## Latest context

This handoff was requested after intro-composition work. The working tree may contain untracked scratch assets/scripts; inspect `git status --short` and stage explicit paths only. This document itself is committed locally; ask the director before pushing this handoff commit if it is not already on the shared remote.
