# Kaarne UI — navigation and dialog contract

This map describes the native shell dispatcher in `src/shell.c`. Arrows are user transitions, not service dependencies. Optional sections and actions are shown only when their capabilities exist. Back returns to the actual entry point unless the transition is explicitly a global workspace entry.

```mermaid
flowchart TD
    Home[Home] --> Settings[Settings]
    Home --> Edit[Edit layout]
    Home --> Folder[Folder]
    Apps[Applications] --> Categories[Categories]
    Categories -->|Select category| Apps
    Categories --> Hidden[Hidden applications]
    Apps --> Properties[Application properties]
    Home --> Properties
    Properties --> ChooseFolder[Choose folder]
    Properties --> Shortcut[Shortcut properties]
    Settings --> Categories
    Settings --> Desktop[Home screen settings]
    Desktop --> Pages[Desktop pages]
    Pages --> Rename[Rename]
    Desktop --> Edit
    Desktop --> Folder
    Desktop --> Shortcut
    Folder --> Pick[Add application]
    Folder --> Rename
    ChooseFolder --> Desktop
    Settings --> Network[Network]
    Settings --> PowerSettings[Power and battery]
    Settings --> Display[Display]
    Settings --> USB[USB]
    Settings --> Personalization[Personalization]
    Settings --> Lock[Screen lock]
    Settings --> Tabs[Application tabs]
    Settings --> StatusBar[Status bar]
    Settings --> Nav[Navigation panel]
    Settings --> Widgets[Widgets]
    Widgets --> WidgetSettings[Widget settings]
    Settings --> Input[Input and language]
    Settings --> About[About system]
    About --> Status[System status]
    PowerSettings --> Idle[Dim / blank / sleep / power-off timers]
    Settings --> Companion[Keyboard / date / identity / CPU / storage / key bindings]
    PowerSettings --> Battery[Battery policy page]
    Display --> DPI[DPI page]
    Personalization --> Theme[Icon theme page]
    Personalization --> Image[Power-off image picker]
    Network --> Connections[Network editor]
    Input --> Locale[Locale page]
    Lock --> Enrollment[Lock settings]
    Shutter[Quick settings] -->|short power| Power[Power actions]
    Shutter -->|hold| Network
    Shutter -->|hold| Display
    Shutter -->|hold| Lock
    Shutter -->|hold| PowerSettings
    Shutter -->|fallback navigation| Home
    Shutter -->|fallback navigation| Apps
    Shutter -->|fallback navigation| Windows[Open windows]
    Shutter -->|fallback navigation| Settings
```

## Transient and completion rules

| Surface | Entry | Cancel / back | Commit |
|---|---|---|---|
| Quick settings | Status tap / Super+F3 | Outside tap, Escape, status tap, external focus loss | Toggle stays open; navigation closes then enters destination |
| Grid dropdown | Home screen settings | Outside tap or Escape / Back closes dropdown only | Save selection; stay in Home screen settings |
| Edit layout | Home or Home screen settings | Restore snapshot, return to actual parent | Save and return to parent |
| Rename | Pages or Folder | Return to parent without writing | Save and return to parent |
| Shortcut properties | Home screen settings or application properties | Return to parent; pending save blocks navigation | On successful helper completion return to parent |
| Folder selection | Application properties | Back to properties | Add and return to properties |
| Folder application picker | Folder | Back to folder | Add and return to folder |
| Remove page confirmation | Pages | Close; no mutation | Remove and stay on Pages |
| Dissolve folder confirmation | Folder | Close; no mutation | Preserve shortcuts, return to parent |
| Restart / shutdown / log out confirmation | Power | Close; no mutation | Authorized system action or end session |
| Operation error | Any | Close / Escape; restore focus | No implicit retry |
| Sleep / lock | Power or system lifecycle | OS-owned wake / authentication | No underlying input replay |

Global Home, Applications and Windows are root entry points. Category results retain their parent and display a back control; explicit global Applications resets the filter. Application close requests follow WM_DELETE_WINDOW / EWMH, never terminate the application forcibly.

## Automated verification

`tests/export-shell.c` uses the actual rendering and transition code in portrait and landscape. Its compact audit verifies non-overlapping in-bounds hit targets; navigation checks cover category drill-down and return, edit/rename/shortcut cancellation, selected-page preservation, and dropdown dismissal. `tests/ui.py` and `tests/tabs.py` exercise X11 events. The map is a review aid, not a claim of complete device qualification.

Long presses on quick controls enter the corresponding section via Settings, so Back returns to the settings index rather than an unrelated workspace. Category browsing and folder picking preserve the previous catalog search context. The X11 transient fixture verifies real filtered pixels, both consumed pointer edges, restored focus, and live window-icon alpha/bounds.

Settings → Panels → Application tabs / Status bar / Navigation panel is the canonical route. Widgets are under Home screen; Keyboard is under Input and language. Power & Battery shows live power_supply data and links to Power saving (sleep and idle stages) and available governor / protection controls. Screen lock opens enrollment directly. Applications is no longer a duplicate application catalog; a distribution may provide its own management app.

Home has no persistent editing or settings buttons below the grid. Open Settings from the shutter or Menu, then Home screen / Edit layout. Widgets are opt-in, use two horizontally adjacent cells, and share identical logical placement in Home and its editor. Disable all widgets returns every reserved cell to shortcuts. If a reduced work area cannot fit all selected widgets while retaining a shortcut cell, the Widgets page explicitly reports this; preferences are preserved.
