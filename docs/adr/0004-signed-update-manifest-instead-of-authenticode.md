# Authenticate updates with a signed manifest instead of Authenticode

Whoever controls the fork's GitHub account or a release download could otherwise push code that every installed copy runs as administrator. The update manifest is therefore signed with an offline ECDSA P-256 key whose public half is built into the app, it carries the SHA-256 of the download, and the app refuses a manifest without a valid signature or a file that does not match.

Authenticode needs a paid certificate; the signed manifest protects the update path for free. The trade-off is that the exe itself is not code-signed, so SmartScreen may warn on a manual download. The key is also a single point of failure: if it is lost, installed copies cannot update through the app and people have to download a new build by hand. Copies older than 3.5.3.2 check nothing.

## Considered options

- Trust HTTPS and the GitHub release alone: rejected, the updater audit rated running an unchecked download elevated as high severity.
- Authenticode signing: rejected for the certificate cost.
