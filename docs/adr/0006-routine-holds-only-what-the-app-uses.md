# Keep only the parts of routine that the app uses

`routine` is a general library: of its 45,684 lines, this app needs about 27,700. The rest was compiled and then thrown away by the linker, but still had to be read, searched and reviewed. It is now deleted from the fork's `routine/`.

A tool did it, not judgement: it removes what the linker discards and accepts the result only if the machine code of every remaining function, the imports and the resources are the same as before.

The cost is that merging from Henry++'s `routine` gives conflicts wherever upstream changes something that was deleted; keep the deletion. A function that is needed later comes back from git history.

## Considered options

- Leave the library whole. Merging stays easy, but upstream was merged rarely and the code is read daily.
- Rewrite the app without `routine`. Smaller still, but it throws away years of fixes for menus, themes and DPI.
