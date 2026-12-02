<p align="center">
  <img src="assets/banner.svg" alt="Kaarne — a Linux desktop for electronic paper" width="100%">
</p>

<p align="center">
  <a href="https://github.com/BlackF1re/kaarne/actions/workflows/build.yml"><img alt="Build" src="https://github.com/BlackF1re/kaarne/actions/workflows/build.yml/badge.svg"></a>
  <a href="LICENSE"><img alt="License: GPL-2.0-or-later" src="https://img.shields.io/badge/license-GPL--2.0--or--later-555555"></a>
  <img alt="X11" src="https://img.shields.io/badge/display-X11-555555">
  <img alt="Language: C11" src="https://img.shields.io/badge/language-C11-555555">
</p>

**Kaarne UI** is a lightweight, independent Linux desktop environment, optimized for electronic paper without requiring it.

## Features

- Native X11 shell with a paged workspace, application catalog and window switching.
- XDG desktop entries, localized metadata, themed icons and standard application launching.
- Rounded grayscale controls, visible focus, static feedback and discrete navigation.
- Configurable pages, folders, custom shortcuts, navigation panel, widgets and themes.
- GNU gettext localization, XIM input and an on-screen keyboard.
- XDG autostart, EWMH window navigation and fullscreen panels.
- Experimental touch PIN and pattern authentication through XSecureLock. The default locker remains system authentication until the touch integration is qualified. For isolated testing, set `KAARNE_TOUCH_LOCK=1` after enrollment; do not use it on a production session.
- Event-driven catalog updates and bounded icon cache.

## Install

Download the Debian package for your architecture from [GitHub Actions](https://github.com/BlackF1re/kaarne/actions/workflows/build.yml).

```sh
sudo apt install ./kaarne_0.2.0_armhf.deb
```

Choose **Kaarne UI** in the X11 session selector, or run `kaarne` in an existing X11 session.

Packages: amd64, arm64, armhf, i386, riscv64, ppc64el, s390x.

## Build

```sh
sudo apt install build-essential pkg-config gettext libx11-dev libxft-dev \
    libfontconfig-dev libxext-dev libcrypt-dev libglib2.0-dev libgdk-pixbuf-2.0-dev
make -j"$(nproc)"
```

## Documentation

[Architecture](docs/architecture.md) · [Design system](docs/design-system.md) · [Controls](docs/controls.md) · [Integration](docs/integration.md) · [Localization](docs/localization.md)

## License

[GPL-2.0-or-later](LICENSE)

### Continuous integration

The [Build workflow](https://github.com/BlackF1re/kaarne/actions/workflows/build.yml) runs once for pull requests, pushes to `main`, and tags. Use **Run workflow** for a standalone feature branch without a pull request. All seven Debian packages build in parallel and retain their existing artifact names. Native tests depend only on the amd64 package, not the cross-architecture matrix. Four isolated jobs cover the session/PSS measurement, genuine idle timers, interface/tabs/lock and unit/control integration. The idle scenarios use four independent X servers and a non-installable test shell (build/test-idle-shell) with two-second test minutes. The real X11 idle counter, events, wake input and provider assertions are unchanged; unit tests separately verify that the production conversion is 60,000 ms per minute. The normal session resource test samples for 15 seconds with the same CPU/PSS limits; a manually dispatched extended session run samples for 65 seconds. Portrait, landscape, tabs and lock scenarios run concurrently on separate X servers. Native tests use the exact build artifacts, without compiling again. Preview files remain in `kaarne-ui-previews`. The separate editable-layout workflow uses the same trigger policy.
