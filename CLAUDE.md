# Rules for this repository

## Always run repocheck before any commit, push or merge

From the top folder, before **each** commit, push and merge (merging a pull request on GitHub
included):

```sh
python3 tools/repocheck.py
```

- **Commit:** run it after the last edit. It reads the files on disk, staged or not.
- **Push:** run it on the commit being pushed, with that branch checked out.
- **Merge:** run it on the merged result before committing or pushing it. For a pull request
  merged on GitHub, merge it in a scratch worktree first and run it there.
- **If it fails, stop.** Fix it or tell the user. Never get past it by loosening `exhume.toml` or
  the script, or by skipping it. If the problem was there before your change, tell the user and ask.

A branch without `tools/repocheck.py` needs `master` merged into it first.

## Clones from before 2026-12-11

The history was rewritten on 2026-12-11 to take proprietary files out. Never push or merge from a
clone made before that: clone again. A clone is an old one if this prints `OLD`:

```sh
git merge-base --is-ancestor 47a127e HEAD 2>/dev/null && echo OLD
```
