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
