# Settings architecture

All settings pages are compiled into the shell from ordinary C declarations in
`src/settings-pages.inc`. The shell owns the page structure, labels, rendering,
navigation, validation and confirmation. There is no external page discovery,
manifest loader, extension registry or module ABI.

The single existing `settings-backend` executable is an on-demand, unprivileged
worker for system state and slow operations. It returns values and dynamic
choices for already compiled fields, not UI definitions. The shell re-reads
actual state after writes, including failures. No extra resident service is
needed. The OS independently authorizes and validates privileged operations.

To customize a distribution, maintain an adapted checkout of a pinned Kaarne
revision in the distribution's build. Change its page declarations and
corresponding backend code directly, then compile and package that version.
The generic Kaarne build has no device-specific branches or plugin hooks.
