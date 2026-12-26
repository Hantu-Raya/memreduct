# Keep routine as a git-ignored clone inside the repository, not a submodule

The app folder is the repository root, and the forked `routine` library that every build compiles in sits inside it at `routine/`, as a separate clone with its own remotes and branch that this repository ignores. This is easy to mistake for an accident: the `.gitmodules` inherited from upstream still describes `routine` as a sibling folder, `../routine`, and the build still accepts it there.

The trade-off is that a commit here does not record which `routine` commit it was built with, as a submodule would, and a fresh checkout needs a second clone on branch `fork/win11-pagefile`.

The signing key deliberately did not move into the repository root with everything else. It would have to be ignored, `git clean -x` deletes ignored files, and a lost key cannot be replaced for installed copies.

## Considered options

- A git submodule. It would record the exact `routine` commit, but the two forks change together, and every `routine` change would need a second commit here to move the pin.
- A sibling folder next to the repository, the earlier layout. It works, and the build still accepts it, but it needs a wrapper folder that is not a repository, so agent setup and project docs had no root to live in.
