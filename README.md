<p align="center">
  <img src="Documentation/assets/ValeciumOS.png" alt="ValeciumOS Element Block" width="150"/>
</p>

<h1 align="center">ValeciumOS</h1>

Valecium OS is a Unix-like operating system that is focused on low-level systems, modular kernel architecture, and study level code.

This has:

- A bootloader
- A kernel
- Userspace programs

## Documentation

Primary source docs live in [`Documents/`](Documents/).

- Project index: [`Documents/index.ad`](Documents/index.ad)
- Build guide: [`Documents/building.ad`](Documents/building.ad)
- Development guide and coding conventions: [`Documents/devel.ad`](Documents/devel.ad)
- Implementation roadmap: [`Documents/roadmap.ad`](Documents/roadmap.ad)

Published docs are available at [docs.vyang.org/valecium](https://docs.vyang.org/valecium/).

## Building

### Docker Build

```bash
# Prebuilt docker image with toolchain and deps
docker run --rm -v $(pwd):/build vincent4486/valeciumos-builder:i686 scons
```

### Native Build (Linux only)

- Install `python3` and `scons` via your package manager.
- Build the cross-compiler toolchain for your target architecture with `scripts/base/toolchain.py`.
- Run `scons`.

Notes:

- Build settings are persisted in `.config` at repository root (auto-created on first run).
- The output iso is at `build/<arch>_<type>/`
- On OS X and Docker, disk image building via `scripts/disk_builder.py` is not supported because mounting is required.

## Build Configuration Reference

Common SCons variables:

- `BuildConfig`: `debug` (default) or `release`
- `BuildArch`: `i686` (default), `x86_64`, `aarch64`
- `BuildType`: `full` (default), `kernel`, `usr`, `image`, `bootloader`
- `ImageComponents`: comma-separated `bootloader,kernel,userland` (default all three)
- `BootSystem`: `grub` (default) or `system`
- `BootType`: `bios` (default) or `efi`

For full build and platform notes, read [`Documents/building.ad`](Documents/building.ad).

## Development and Contributing

Start with [`Documents/devel.ad`](Documents/devel.ad), which covers:

- Build/development workflow
- Git and patch submission expectations
- Coding style, naming, and commenting conventions
- Architecture separation and HAL strategy

If you plan a larger feature, check [`Documents/roadmap.ad`](Documents/roadmap.ad) to align with current priorities.

## Licensing

Project licensing summary is in [`COPYING`](COPYING). Individual license texts are in [`LICENCES/`](LICENCES/).
