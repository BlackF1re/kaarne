<p align="center">
  <img src="assets/banner.svg" alt="Kaarne UI — A Linux desktop for electronic paper. By BlackF1re." width="100%">
</p>

<p align="center">
  <a href="https://github.com/BlackF1re/kaarne/actions/workflows/build.yml"><img alt="Build" src="https://github.com/BlackF1re/kaarne/actions/workflows/build.yml/badge.svg"></a>
  <img alt="X11" src="https://img.shields.io/badge/display-X11-555555">
  <img alt="C11" src="https://img.shields.io/badge/language-C11-555555">
  <a href="LICENSE"><img alt="GPL-2.0-or-later" src="https://img.shields.io/badge/license-GPL--2.0--or--later-555555"></a>
</p>

**Kaarne UI** is an independent, lightweight Linux desktop environment designed for electronic paper. Familiar Linux applications, a quiet interface and a small resource footprint — on E Ink and conventional X11 displays alike.

## Designed for paper

- **Clarity.** Grayscale controls, large touch targets and deliberate, animation-free navigation.
- **Freedom.** Customizable workspaces, folders, widgets, themes and edge-mounted panels.
- **Familiarity.** An application catalog, window tabs, quick settings, system settings and an on-screen keyboard.
- **Efficiency.** A native C11 shell, event-driven rendering and on-demand helpers. No compositor required; a 6 MiB resident shell memory budget.

## Get Kaarne UI

Download and extract the Debian 13 package for your architecture from [**GitHub Actions**](https://github.com/BlackF1re/kaarne/actions/workflows/build.yml).

```sh
sudo apt install ./kaarne_*.deb
```

Select **Kaarne UI** at login, or run `kaarne` inside an existing X11 session with an EWMH-compatible window manager.

amd64 · arm64 · armhf · i386 · riscv64 · ppc64el · s390x

<details>
<summary>Build from source</summary>

```sh
sudo apt install build-essential pkg-config gettext libcrypt-dev libx11-dev \
    libxext-dev libxtst-dev libxi-dev libxkbcommon-dev libatspi2.0-dev \
    libxft-dev libfontconfig-dev libglib2.0-dev libgdk-pixbuf-2.0-dev
make -j"$(nproc)"
```

</details>

## Explore

[Design system](docs/design-system.md) · [Architecture](docs/architecture.md) · [Integration](docs/integration.md) · [Settings provider](docs/settings-provider.md) · [Navigation](docs/navigation.md) · [Control API](docs/controls.md) · [Localization](docs/localization.md)

Interface previews are available in the `kaarne-ui-previews` and editable layout artifacts of the [Build workflow](https://github.com/BlackF1re/kaarne/actions/workflows/build.yml).

Hardware integration and experimental session locking are documented in [Integration](docs/integration.md).

---

Free and open-source software under the [GPL-2.0-or-later](LICENSE).
