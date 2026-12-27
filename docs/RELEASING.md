# Releasing

## Remotes and permission

- Push, tag and release only when the user asks.
- Push to `fork` (`github.com/Hantu-Raya/{memreduct,routine}`). `origin` is Henry++'s upstream: never push there.

## VERSION is live

`VERSION` is the update manifest read by every installed copy. **Pushing it to `fork/win11-pagefile` publishes an update immediately.**

It holds `memreduct=<ver>|<release exe url>|<sha256>;`, then `language=<timestamp>|<url>|<sha256>;`, then the signature record. LF separators, no trailing newline. What the app accepts is in [Update authentication](ARCHITECTURE.md#update-authentication).

## Signing

- The private key lives outside the repo. Never commit `*.pem`.
- Sign with `sign_version.py`, which needs the Python `cryptography` package. Its `verify` applies the app's exact rules and takes the private or public key:

  ```powershell
  python sign_version.py verify <key.pem>
  ```

- `release <private.pem> <version> <exe>` rewrites the `memreduct=` record (version, that version's asset URL, the exe's SHA-256) and the `language=` record, and signs. The language record comes from `bin/memreduct.lng` as committed in the tag `v<version>`, and its URL points to that tag, so the tag must exist here and on `fork`. A record without a hash is refused. Run `python sign_version.py` with no arguments for the other commands.
- The release exe itself is not code-signed (SmartScreen may warn). Don't claim otherwise.

## Release order

The order matters: `VERSION` goes last, after the published asset is proven.

1. Bump `APP_VERSION` and `APP_VERSION_RES` (`3.5.3.N`) in `src/app.h`.
2. Add a `CHANGELOG.md` entry: CRLF, `\-` bullets with blank lines between them, newest entry first.
3. [Build](BUILD.md) and [test](TESTING.md).
4. If `bin/memreduct.lng` changed since the last release, raise `000=` in its `[Russian]` section to the current Unix time: that is the version the app compares. Then tag `v3.5.3.N` and push the tag.
5. Create a GitHub release with the asset `memreduct-plusplus-3.5.3.N-x64.exe` plus its SHA-256. Download it back and verify the hash.
6. Only then run `sign_version.py release` against the **downloaded** asset, run `verify`, and push `VERSION`. Every installed copy acts on it.

Earlier release assets, notes and checksums are in `local/release/` (ignored by git, this PC only).

## What cannot be undone

- **A pushed `VERSION`.** It is published immediately, and a later commit does not reach back into a copy that already updated. Fix forward with a higher version.
- **A replaced release asset.** `VERSION` pins its SHA-256, so changing the file under a published URL makes every download fail the hash check.
- **A lost private key.** Installed copies trust only the public key built into them; without the private half, users have to download a new build by hand.
- **A leaked private key.** Its holder can sign manifests that installed copies accept. Keep it outside the repo and never commit `*.pem`.
