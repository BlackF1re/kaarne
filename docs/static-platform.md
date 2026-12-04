# Compiled-in platform settings (migration API)

Kaarne can link a trusted distribution-owned C source into the unprivileged
shell. The source defines `kaarne_platform_register(KsCatalog *, bool russian)`
and uses the page/field structures in `src/settings-provider.h`. There is no
dynamic library or resident process. A normal build does not link any module.

```sh
make PLATFORM_SRC=/absolute/path/to/platform.c
```

Optional `PLATFORM_CFLAGS` and `PLATFORM_LIBS` apply to the external source and
the shell link, respectively. Export the same variables when running the
packaging script. The build tracks changes to this configuration.

Register a page with `ks_register_native`. The catalog copies the C definitions;
the module owns no runtime UI memory. The initial migration API supports
read-only status, switches, fixed choices and actions. A matching legacy
external page (same ID, parent and slot) is replaced in place; a compiled-in
page cannot replace a Kaarne builtin or a section. Non-migrated legacy pages
remain unchanged.

A native read callback runs in the shell, with its existing X11 Display passed
as an opaque pointer. Keep reads short and bounded (for example a sysfs
attribute or a query on the existing X connection). Return false when the
actual value is unavailable; do not invent a default. Set the field's actual
value, and use `ks_native_status` for a status string. The shell copies the
actual value to the draft on every read.

A native write callback fills an argv array with an absolute executable path,
fixed operation and validated values, terminated by NULL. It must not execute
the operation itself, run a shell, or elevate the shell process. Kaarne uses its
existing asynchronous job slot, timeout, confirmation and readback path. A
distribution can use e.g. `/usr/bin/doas -n /usr/libexec/vendor/control ...`.
The authorized controller must independently validate every operation and
argument. This interface is not a privilege boundary.

This is a staged replacement for external settings pages, not a new plugin
protocol or a stable binary ABI. Keep legacy pages until their replacements
and actual device behavior are qualified. Do not use synchronous read
callbacks for slow service operations.
