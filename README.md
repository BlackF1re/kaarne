<p align="center">
  <img src="assets/kaarne.png" alt="Kaarne" width="144">
</p>

<h1 align="center">Kaarne</h1>

An ultra-lightweight, full-featured Linux desktop environment bringing a modern user experience to E-Ink devices.

## Status

Early development. The control library is the first milestone; the desktop shell is not implemented yet.

## Design

- Native C11, Xlib and Xft.
- White-first grayscale UI, rounded controls and visible focus.
- Event-driven updates, no animation, compositor or resident UI helpers.
- Standard X11 clients remain independent.
- PocketBook 626 Plus (ARMv7, 256 MiB) is the reference target.

## Build

Dependencies: a C compiler, make, pkg-config, libX11, libXft, Fontconfig and development headers.

On Debian:

```sh
sudo apt install build-essential pkg-config libx11-dev libxft-dev libfontconfig-dev
make
```

Tests: install `xvfb` and `xauth`, then run `make check`.
See [the build workflow](.github/workflows/build.yml) for native and armhf builds.

## Documentation

- [Architecture](docs/architecture.md)
- [Design system](docs/design-system.md)
- [Control API](docs/controls.md)

## License

GPL-2.0-or-later. See [LICENSE](LICENSE).
