# Contributing

Thanks for your interest. Rediviva is a hobby project maintained by one
person, so reviews may take a while. Small, focused contributions are the
easiest to review and the most likely to be merged.

## Before you start

- For bugs, open an issue first and include your device model and version.
- For larger changes or new features, open an issue to discuss the idea
  before writing code.
- Security problems should be reported privately. See SECURITY.md.

## Pull requests

- Create a branch for your change. Do not work directly on main.
- Keep each pull request to one topic.
- Explain what the change does and why it is needed.
- Describe how you tested it. Keep these separate:
  - Host or unit tests you ran
  - Whether the build succeeded
  - What you tested on real hardware, and on which device

Changes that affect device behavior should be tested on real hardware
before they are merged. Supported test devices are 640x480 Allwinner H700
handhelds such as the RG35XX Pro, RG35XX SP, and RG40XXV.

## Code style

- Prefer plain, readable source over clever code.
- Comment anything that is not obvious, especially hardware-specific values.
- Patches must be normal, readable diff or source files. Base64-encoded
  patches, opaque generated fixups, or binary blobs applied at build time
  will not be accepted.
- Follow the existing project structure rather than adding new layers.

## AI-assisted contributions

AI-assisted changes are fine, as long as you have read and understood the
change and tested it as described above.

## License

By contributing, you agree that your contribution is licensed under the
same license as this repository.