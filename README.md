# Keybinds

![Keybinds](screenshot.png)

Change Hyprland shortcuts from one window, with the conflict already on screen
before you press Apply. Keybinds reads the live bindings from Hyprland and the
Omarchy Lua config, marks chords that more than one action already uses, and
captures a new chord through the Wayland keyboard-shortcuts inhibitor — so
`SUPER + T` reaches the window instead of toggling a window behind it.

One window, one job: change a chord. It writes only a small marked block at the
end of `~/.config/hypr/bindings.lua`, reloads Hyprland, and puts the previous
file back if Hyprland does not pick the change up.

## Features

- Every active keyboard shortcut, with its action and its live chord.
- Create a new shortcut: record a chord, name it, and give it a command.
- Delete a shortcut you never use: its chord is unbound and stays free for
  something else. Undo restores it.
- Conflicts are marked in the list and counted in the header. The detail pane
  names the other action sharing the chord.
- Capture takes the keyboard away from the compositor, so a chord that is
  already bound can be pressed and shown as a conflict.
- A free chord applies directly. A chord used by one other shortcut offers
  **Swap shortcuts**, which keeps both actions.
- Atomic writes, a backup in `~/.local/state/keybinds/backups`, `hyprctl
  reload`, and automatic rollback if the live binding does not appear.
- Undo and redo for every applied change.
- Follows the Omarchy accent, Hyprland's corner rounding, and the language from
  Setup > Language. Omarchy's default shortcut descriptions are translated with
  Omarchy's own keybinding catalogs.

## Install

```sh
bin/install        # makepkg -fsi, installs the package; needs sudo
bin/install-local  # no root: ~/.local/bin and ~/.local/share/applications
```

The app then appears in the Omarchy launcher under `Super + Space`.

## Keyboard

| Key | Action |
| --- | --- |
| `?` | Show every shortcut |
| `N` | Create a new shortcut |
| `Q` | Quit |
| `Space`, `Enter` | Change the selected shortcut |
| `/` | Focus the search field |
| `Esc` | Clear the search, close the help, or cancel a change |
| `↑`, `↓` | Move through the list |
| `C` | Show only conflicts |
| `R` | Reload shortcuts from Hyprland |
| `Ctrl+Z` | Undo the last change |
| `Ctrl+Shift+Z` | Redo the last change |

While changing a shortcut: a key combination captures it, `Enter` or `Space`
applies it, `S` swaps with the conflicting shortcut when that is possible, and
`Esc` cancels. Double-clicking a row also starts a change.

## What gets written

Everything Keybinds changes lives between two markers at the end of
`~/.config/hypr/bindings.lua`:

```lua
-- BEGIN keybinds (managed by Keybinds; this block is overwritten)
hl.unbind("SUPER + RETURN")
-- keybinds: {"base":"SUPER + RETURN","baseDisplay":"SUPER + RETURN","description":"Terminal","chord":"SUPER + T"}
o.bind("SUPER + T", "Terminal", "omarchy-launch-terminal")
-- END keybinds
```

Everything above the block is left alone. A shortcut created inside Keybinds
has no `hl.unbind`, because it never existed anywhere else:

```lua
-- keybinds: {"chord":"SUPER + SHIFT + R","created":true,"description":"SSH"}
o.bind("SUPER + SHIFT + R", "SSH", "alacritty -e ssh your-server")
```

A deleted shortcut keeps the unbind and drops the bind, which frees the chord:

```lua
-- keybinds: {"base":"SUPER + F","description":"Change wallpaper","removed":true,"chord":"SUPER + F"}
```

The file is written with `QSaveFile`
and the original permissions, a timestamped backup is kept, and `hyprctl
reload` runs immediately. If the new chord does not show up in Hyprland's live
bindings, the previous contents are restored and reloaded.

## Shortcuts Keybinds leaves alone

Some shortcuts are deliberately read-only, and the detail pane explains why:

- actions written as Lua functions that cannot be rebuilt from the live data;
- hold shortcuts, which Hyprland binds as a press/release pair;
- chords shared by more than one action, because `hl.unbind` removes the whole
  chord and Keybinds will not silently drop the other action;
- mouse, switch, and submap bindings, which are not keyboard chords.

## Build and test

```sh
bin/build   # qmake6 + make into build/keybinds
bin/test    # Qt Test, offscreen, no display needed
```

Build dependencies: `qmake6`, `make`, a C++ compiler, `wayland-scanner` from
`wayland`, `wayland-protocols`, and `libxkbcommon`. At runtime Keybinds uses
`hyprctl` and `lua`.

`KEYBINDS_DEMO=1` runs the window with made-up shortcuts, which is how the
screenshot above is made without touching a real configuration.

## License

MIT. The theme and language handling follow Omacut and Monologue (MIT, David
Heinemeier Hansson), and the Lua bind scan follows Omarchy's
`omarchy-menu-keybindings` (MIT, David Heinemeier Hansson and contributors).
