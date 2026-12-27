# Hyprland before 0.57 (`hyprland.conf`)

[← Back to the README](../README.md)

Hyprland 0.57 replaced the hyprlang config (`hyprland.conf`) with the Lua config, and plugins can no longer add dispatchers or config keywords there. On Hyprland 0.57+, use the [Lua API](lua-api.md).

This page is for older Hyprland versions, which this version of the plugin doesn't support. There, use the [original plugin](https://github.com/levnikmyskin/hyprland-virtual-desktops): `hyprpm add https://github.com/levnikmyskin/hyprland-virtual-desktops` picks the plugin version that matches your Hyprland. Load it with `exec-once = hyprpm reload -n`, or `plugin = /absolute/path/to/virtual-desktops.so`, in `hyprland.conf`.

- [Dispatchers](#dispatchers)
- [Sticky rules](#sticky-rules)
- [Example config](#example-config)

## Dispatchers

This plugin exposes a few dispatchers. You use them in `bind`s and with `hyprctl dispatch`.

| Dispatcher                                | description                                                                                                              | type                                 | example                                               |
| ----------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ | ------------------------------------ | ----------------------------------------------------- |
| vdesk [vdesk]                             | Changes to virtual desktop `vdesk`                                                                                       | see below                            | `vdesk 3` or `vdesk coding`                           |
| lastdesk                                  | Changes to last visited virtual desktop                                                                                  | `none`                               | `lastdesk`                                            |
| movetodesk vdesk(, window)                | Moves the active/selected window to the specified `vdesk`                                                                | `vdesk`, optional window, see below  | `movetodesk 2` or `movetodesk 2,title:kitty`          |
| movetodesksilent vdesk(, window)          | same as `movetodesk`, but doesn't switch to desk                                                                         | same as above                        | same as above                                         |
| movetolastdesk (window)                   | Moves the active/selected window to the last visited `vdesk`                                                             | optional window                      | `movetolastdesk` or `movetolastdesk title:kitty`      |
| movetolastdesksilent (window)             | same as `movetolastdesk`, but doesn't switch to desk                                                                     | same as above                        | same as above                                         |
| movetoprevdesk (cycleback)(,window)       | Moves the active/selected window to the previous `vdesk`. If `cycleback == 1 and vdesk == 1`, moves to vdesk with max id | optional 1 for true, optional window | `movetoprevdesk 1` or `movetoprevdesk ,title:kitty`   |
| movetoprevdesksilent (cycleback)(,window) | same as `movetoprevdesk`, but doesn't switch to desk                                                                     | same as above                        | same as above                                         |
| movetonextdesk (cycle)(, window)          | Moves the active/selected window to the next `vdesk`. If `cycle == 1 and vdesk == max`, moves to vdesk 1                 | optional 1 for true, optional window | `movetonextdesk 1` or `movetonextdesk ,title:kitty`   |
| movetonextdesksilent (cycle)(, window)    | same as `movetonextdesk`, but doesn't switch to desk                                                                     | same as above                        | same as above                                         |
| vdeskreset (vdesk)                        | reset layouts on `vdesk` or on all vdesks if no argument is given (see [Layouts](workspaces-and-layouts.md#layouts))                              | optional vdesk, see below            | `vdeskreset` or `vdeskreset 2` or `vdeskreset coding` |
| prevdesk                                  | go to the previous existing vdesk. Does nothing on the first one                                                         | `none`                               | `prevdesk`                                            |
| nextdesk                                  | go to the next existing vdesk. Does nothing on the last one                                                              | `none`                               | `nextdesk`                                            |
| backcyclevdesks                           | backward cycle between currently existing vdesks. Goes back to vdesk with max id when at vdesk 1                         | `none`                               | `backcyclevdesks`                                     |
| cyclevdesks                               | cycle between currently existing vdesks. Goes back to vdesk 1 if next vdesk does not exist                               | `none`                               | `cyclevdesks`                                         |

> BREAKING v2.1.0: `prevdesk` dispatcher was renamed to `lastdesk`. `prevdesk` has a new functionality: it goes to the previous desk. If you were using `prevdesk`, please update your config.

A `vdesk` is given by ID (e.g. `2`) or name (e.g. `coding`), and is created on the fly if it doesn't exist. See [vdesk ids and names](../README.md#vdesk-ids-and-names).

The `movetodesk` and `movetodesksilent` dispatchers work similarly to
Hyprland's `movetoworkspace` and `movetoworkspacesilent` dispatchers. See [Hyprland's wiki](https://wiki.hyprland.org/Configuring/Dispatchers/#list-of-dispatchers). Of course, make sure to use the `vdesk` syntax above instead of Hyprland's.

## Sticky rules

What sticky rules do is described in the [README](../README.md#sticky-rules). In `hyprland.conf` they are a keyword: place them at the top level of the config, where you'd put window rules too (they are not a plugin config value).

### Syntax

```bash
stickyrule = window,vdesk
```

- `window` identifier has the same syntax as [Hyprland's windowrule window](https://wiki.hyprland.org/Configuring/Window-Rules/#window-rules-v2) identifier;
- `vdesk` identifier is a vdesk ID or name, as for the dispatchers.

### Examples

`stickyrule = class:^(kittysticky)$,3`
`stickyrule = title:thunderbird,mail`

## Example config

See [Configuration values](../README.md#configuration-values) for what each option does.

```ini
stickyrule = class:^(kittysticky)$,3
stickyrule = title:thunderbird,mail

plugin {
    virtual-desktops {
        names = 1:coding, 2:internet, 3:mail and chats
        cycleworkspaces = 1
        rememberlayout = size
        notifyinit = 0
        verbose_logging = 0
        monitor_order = DP-2, DP-1, DP-3
    }
}
```
