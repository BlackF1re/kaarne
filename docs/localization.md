# Localization

Kaarne uses the system locale and GNU gettext.

- Environment: LANG, LC_ALL, LC_MESSAGES and LANGUAGE.
- Domain: kaarne.
- Catalogs: /usr/share/locale/LANGUAGE/LC_MESSAGES/kaarne.mo.
- Desktop entry translations: GIO and standard XDG locale keys.
- Text input: XIM and UTF-8.
- Font fallback: Fontconfig and Xft.

Run `make pot` to extract messages. Add or update a PO catalog in `po/`; `make` compiles it using msgfmt.

Launch with a generated system locale, for example:

```sh
LANG=ru_RU.UTF-8 kaarne
```

CI compares the Russian catalog with extracted source messages and validates format specifiers.


The power-off image picker shares the same catalog, palette and typography. Its preview remains white-paper grayscale regardless of the selected interface theme.

Native controls use the `kaarne` gettext catalog. Provider manifests declare English and Russian labels; stable identifiers are never translated.
