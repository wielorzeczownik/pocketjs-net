# Security

Thanks for taking the time to look. Please report vulnerabilities privately through [GitHub Security Advisories](https://github.com/wielorzeczownik/pocketjs-net/security/advisories/new) instead of a public issue, so there's a chance to fix them first. You'll be credited in the release notes unless you'd rather not be. Only the latest release gets fixes.

## In scope

- the loader and the mailbox it serves requests through
- TLS and certificate checks
- KIRK randomness and the PPSSPP detection that decides when it is used
- image decoding
- the SDK (`net`, `image`, `wifi`)

Problems in PocketJS, ARK, curl, Mbed TLS or the image libraries belong to those projects. If a vulnerable version is pinned here, please still let us know so it can be bumped.

## Using it safely

- Don't send real secrets from PPSSPP. It has no KIRK, so the keys there are weak and predictable.
- Requests and responses briefly sit on the Memory Stick as plain files. Anyone with the card can read them.
