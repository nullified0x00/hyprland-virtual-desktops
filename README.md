# Virtual desktops for Hyprland ![hyprico](.github/hyprland.ico)

`virtual-desktops` is a plugin for the [Hyprland](https://github.com/hyprwm/Hyprland) compositor. It manages the workspaces of all your screens as if they were a single virtual desktop.

> [!NOTE]
> This is an unofficial version of [hyprland-virtual-desktops](https://github.com/levnikmyskin/hyprland-virtual-desktops), built for Hyprland 0.57 and newer, which use the Lua config (`hyprland.lua`). 
> 
> The old hyprlang config (`hyprland.conf`) is not supported. On older Hyprland versions, use the [original plugin](https://github.com/levnikmyskin/hyprland-virtual-desktops) instead.

## Table of contents

- [What is this exactly?](#what-is-this-exactly)
- [Requirements](#requirements)
- [Installation](#installation)
  - [With hyprpm (recommended)](#with-hyprpm-recommended)
  - [Building manually](#building-manually)
  - [Installing on NixOS with home-manager](#installing-on-nixos-with-home-manager)
  - [Plugin permissions](#plugin-permissions)
  - [Loading order with the Lua config](#loading-order-with-the-lua-config)
- [How does this work?](#how-does-this-work)
  - [It's just workspaces, really](#its-just-workspaces-really)
  - [vdesk ids and names](#vdesk-ids-and-names)
  - [Focusing a workspace of another vdesk](#focusing-a-workspace-of-another-vdesk)
- [Usage](#usage)
  - [Lua config](#lua-config)
  - [Hyprland before 0.57](#hyprland-before-057)
  - [Sticky rules](#sticky-rules)
  - [Hyprctl commands](#hyprctl-commands)
  - [Hyprland IPC events](#hyprland-ipc-events)
- [Configuration values](#configuration-values)
  - [Example config](#example-config)
- [Layouts](#layouts)
- [Integration](#integration)
  - [waybar-vd](#waybar-vd)
  - [noctalia-virtual-desktops](#noctalia-virtual-desktops)
- [Help, Hyprland is being weird!](#help-hyprland-is-being-weird)
  - [It's actually the plugin 😱](#its-actually-the-plugin-)
- [Credits](#credits)

---

<br>

## What is this exactly?

In Hyprland, each screen has its own set of workspaces. Say you have two monitors, with workspace 1 on screen 1 and workspace 2 on screen 2:

- When you switch from workspace 1 to 2, Hyprland simply focuses your second screen.
- When you switch to workspace 3, your active screen shows workspace 3, while the other screen stays on whatever workspace it was on.

A virtual desktop (vdesk), instead, is like a single workspace that spans all your screens (internally, it is still _n_ workspaces on your _n_ monitors). If you've used KDE Plasma or GNOME with multiple screens, this plugin replicates that behaviour. Taking the same example:

- You start on virtual desktop 1. You open your web browser on your first screen and an IDE on your second screen.
- When you switch to virtual desktop 2, both screens switch to empty workspaces. There, you open your email client and your favourite chat app.
- When you switch back to virtual desktop 1, your web browser and IDE come back on screens 1 and 2, and vice versa when you go back to virtual desktop 2.

---

<br>

## Requirements

- **A Hyprland release, 0.57 or newer.** This version of the plugin uses Hyprland's Lua config (`hyprland.lua`), the only config format since Hyprland 0.57. For older Hyprland versions, see [Hyprland before 0.57](docs/hyprlang.md).
- **The same Hyprland version you build against.** The plugin must be built against the headers of the *exact* Hyprland version you run, otherwise it refuses to load with a "Mismatched headers" notification. Rebuild it after every Hyprland update (`hyprpm update` does that for you).
- **Build tools:** `git`, `make`, `cmake` (3.27+), `pkg-config` and a C++ compiler with C++26 support (a recent GCC or Clang, like the one your Hyprland was built with).
- **Libraries (development files):** Hyprland's headers, `libdrm`, `pixman`, `re2` and **Lua 5.5**. It must be Lua 5.5, the version Hyprland itself uses: the build refuses other versions.

| Distribution | Packages |
| ------------ | -------- |
| Arch Linux | `hyprland` (includes its headers), `git`, `make`, `cmake`, `pkgconf`, `gcc`, `lua`, `libdrm`, `pixman`, `re2` |
| Debian testing/unstable | `git`, `make`, `cmake`, `pkg-config`, `g++`, `liblua5.5-dev`, `libdrm-dev`, `libpixman-1-dev`, `libre2-dev` |
| Fedora 45+ | `git`, `make`, `cmake`, `pkgconf-pkg-config`, `gcc-c++`, `lua-devel`, `libdrm-devel`, `pixman-devel`, `re2-devel` |

If your distribution doesn't ship Hyprland's headers, `hyprpm update` downloads them, and hyprpm uses them automatically. To check what a manual build will use, `pkg-config --modversion hyprland` should print the version that `hyprctl version` reports, and `pkg-config --modversion lua` (or `lua5.5`) should print 5.5.x.

> [!IMPORTANT]
> **On `hyprland-git`:** only official Hyprland releases are supported. On the latest Hyprland commit, the plugin may not build or work. Check the original project's [dev branch](https://github.com/levnikmyskin/hyprland-virtual-desktops/tree/dev) and [open pull requests](https://github.com/levnikmyskin/hyprland-virtual-desktops/pulls?q=is%3Apr+is%3Aopen+sort%3Aupdated-desc) for work on the next Hyprland release.

---

<br>

## Installation

### With hyprpm (recommended)

[hyprpm](https://wiki.hyprland.org/Plugins/Using-Plugins/#hyprpm) is Hyprland's plugin manager. It fetches the matching Hyprland headers, builds the plugin and loads it:

```bash
hyprpm update                                                          # fetch/update headers for your Hyprland version
hyprpm add https://github.com/nullified0x00/hyprland-virtual-desktops # download and build the plugin
hyprpm enable virtual-desktops                                         # enable it
hyprpm reload                                                          # load it into the running Hyprland
```

To load it on every start, run `hyprpm reload -n` when Hyprland starts:

```lua
-- hyprland.lua
hl.on("hyprland.start", function()
    hl.exec_cmd("hyprpm reload -n")
end)
```

(Before Hyprland 0.57: `exec-once = hyprpm reload -n` in `hyprland.conf`.)

After a Hyprland update, run `hyprpm update` again: it rebuilds your plugins against the new version.

**Installing a local copy:** hyprpm builds from git, so it only sees **committed** changes. Commit your changes first, then run `hyprpm add /path/to/your/clone`. If another plugin named `virtual-desktops` is already loaded, unload it first (`hyprpm disable virtual-desktops`, or `hyprctl plugin unload <path>`), or restart Hyprland.

<br>

### Building manually

```bash
git clone https://github.com/nullified0x00/hyprland-virtual-desktops
cd hyprland-virtual-desktops
make all
```

This builds `virtual-desktops.so` in the repository's root directory (`make debug` builds it with debug info). Then load it:

- For a quick test, into the running Hyprland:

  ```bash
  hyprctl plugin load "$PWD/virtual-desktops.so"
  ```

- Permanently, from your config:

  ```lua
  hl.plugin.load("/absolute/path/to/virtual-desktops.so")
  ```

A startup notification confirms that the plugin was loaded (turn it off with the [`notifyinit`](#configuration-values) option). `hyprctl plugin list` shows the loaded plugins.

<br>

### Installing on NixOS with home-manager

See [Installing on NixOS with home-manager](docs/nixos.md) for an example flake.

<br>

### Plugin permissions

If you turned on Hyprland's `ecosystem:enforce_permissions`, allow the tool that loads the plugin. For hyprpm:

```lua
hl.permission({ binary = "/usr/(bin|local/bin)/hyprpm", type = "plugin", mode = "allow" })
```

<br>

### Loading order with the Lua config

Hyprland loads plugins after it first reads your config. On that first pass, `hl.plugin.virtual_desktops` doesn't exist yet, so wrap calls to the plugin that run while the config loads in `if hl.plugin.virtual_desktops then ... end`. Calls inside keybind callbacks don't need this. Once the plugin is loaded, it reloads the config, and the wrapped calls run then. See the [Lua API conventions](docs/lua-api.md#conventions).

> [!CAUTION]
> **Never guard `hl.plugin.load` itself.** It must run on every config pass: Hyprland unloads any plugin that a pass doesn't load. With `if not hl.plugin.virtual_desktops then hl.plugin.load(...) end`, each pass flips the plugin between loaded and unloaded, and every load reloads the config again. Hyprland gets stuck in that loop, with a black screen.
>
> ```lua
> hl.plugin.load("/absolute/path/to/virtual-desktops.so")     -- always, unguarded
>
> if hl.plugin.virtual_desktops then                          -- only the calls to the plugin
>     hl.plugin.virtual_desktops.set_names({ "coding", "web" })
> end
> ```

---

<br>

## How does this work?

### It's just workspaces, really

Internally, the plugin ties _n_ workspaces to your _n_ screens for each virtual desktop. On virtual desktop 1 you have workspace 1 on screen 1 and workspace 2 on screen 2; on virtual desktop 2, workspace 3 on screen 1 and workspace 4 on screen 2, and so on.

If you focus another workspace on a virtual desktop, the plugin remembers it, and the virtual desktop keeps that layout (see [Layouts](#layouts)).

**Note:** screen 1 and screen 2 are not necessarily the screens you think of as first and second: screen 1 is not always your left screen. Use the [`monitor_order`](#configuration-values) option to set the order.

More on how vdesks and workspaces fit together, and how layouts are remembered: [Workspaces and layouts](docs/workspaces-and-layouts.md).

### vdesk ids and names

Wherever the plugin takes a vdesk, you can give it:

- an ID, e.g. `1` or `2`;
- a name, e.g. `coding`, `internet` or `mail and chats` (see the [`names`](#configuration-values) option).

A vdesk that doesn't exist yet is created on the fly. A name that isn't configured gets the next free vdesk ID, and the plugin remembers that pairing even after Hyprland removes the vdesk's workspaces.

### Focusing a workspace of another vdesk

A workspace belongs to exactly one vdesk. When a workspace of another vdesk comes into focus (an app asks for focus, you focus one of its windows, ...), the plugin switches to that vdesk, so all your monitors stay on the same vdesk. `lastdesk` takes you back. See [Focusing a workspace of another vdesk](docs/workspaces-and-layouts.md#focusing-a-workspace-of-another-vdesk) for details.

---

<br>

## Usage

### Lua config

With the Lua configuration format (`hyprland.lua`, Hyprland 0.57+), the plugin exposes its functions under `hl.plugin.virtual_desktops`:

```lua
local vd = hl.plugin.virtual_desktops

for i = 1, 9 do
    hl.bind("SUPER + " .. i, function() vd.vdesk(i) end)                -- switch to vdesk i
    hl.bind("SUPER + SHIFT + " .. i, function() vd.movetodesk(i) end)   -- move the focused window there
end
hl.bind("CTRL + ALT + Left", function() vd.prevdesk({ cycle = true }) end)
hl.bind("CTRL + ALT + Right", function() vd.nextdesk({ create = true }) end)
```

| | Functions |
| - | --------- |
| Switching vdesks | `vdesk`, `lastdesk`, `nextdesk`, `prevdesk` |
| Moving windows | `movetodesk`, `movetolastdesk`, `movetonextdesk`, `movetoprevdesk` |
| Querying state | `get_active_vdesk`, `get_last_vdesk`, `get_vdesk`, `get_vdesks`, `get_layout`, `get_windows`, `get_monitors`, `get_config`, `get_version` |
| Configuration | `set_names`, `get_names`, `stickyrule`, `get_stickyrules`, `vdeskreset` |
| Events | `virtual_desktops.vdesk_changed` (for `hl.on`) |

**See the [Lua API](docs/lua-api.md)** for every function, its options and examples.

### Hyprland before 0.57

Older Hyprland versions use the hyprlang config (`hyprland.conf`), which this version of the plugin doesn't support. There, the [original plugin](https://github.com/levnikmyskin/hyprland-virtual-desktops) provides dispatchers (`vdesk`, `movetodesk`, `nextdesk`, ...) for your `bind`s and `hyprctl dispatch`, and the `stickyrule` keyword:

```ini
bind = SUPER, 1, vdesk, 1
bind = SUPER SHIFT, 1, movetodesk, 1
```

**See [Hyprland before 0.57](docs/hyprlang.md)** for every dispatcher and an example config. Hyprland 0.57 removed `hyprland.conf`, along with plugin dispatchers and keywords: from 0.57 on, use the [Lua API](docs/lua-api.md).

### Sticky rules

A sticky rule keeps the windows it matches on a given vdesk. A matched window is moved there:

1. when the window opens (like [Hyprland's `workspace` window rule](https://wiki.hyprland.org/Configuring/Window-Rules/#window-rules-v2), but for vdesks);
2. every time a monitor is connected or disconnected.

When a matched window opens, you are switched to its vdesk too, unless the rule sets `follow = false` (Lua table rules only).

> [!WARNING]
> Don't combine a sticky rule with Hyprland's `workspace` window rule for the same window: the two would fight over where the window goes.

```lua
-- Lua config, see stickyrule in the Lua API
vd.stickyrule({ match = { class = "^(kittysticky)$" }, desk = 3 })
```

```ini
# hyprland.conf (Hyprland before 0.57)
stickyrule = class:^(kittysticky)$,3
```

See [`stickyrule`](docs/lua-api.md#stickyrulerule) (Lua) or [the `stickyrule` keyword](docs/hyprlang.md#sticky-rules) (before 0.57).

### Hyprctl commands

The plugin adds a few `hyprctl` commands, used as `hyprctl <command> <args>`:

| Command           | description                                                                                          | args                                              | example                                                                    |
| ----------------- | ---------------------------------------------------------------------------------------------------- | ------------------------------------------------- | -------------------------------------------------------------------------- |
| printdesk (vdesk) | Prints the given vdesk, or the active vdesk if no argument is given | optional vdesk, see [above](#vdesk-ids-and-names) | `hyprctl printdesk` or `hyprctl printdesk 2` or `hyprctl printdesk coding` |
| printstate        | Prints the state of all vdesks                                                                           | `none`                                            | `hyprctl printstate`                                                       |
| printlayout       | Prints the layout of the active vdesk                                                                | `none`                                            | `hyprctl printlayout`                                                      |

All commands support JSON output with `hyprctl -j`. From Lua, use the query functions ([`get_vdesk`](docs/lua-api.md#get_vdeskdesk), [`get_vdesks`](docs/lua-api.md#get_vdesks), [`get_layout`](docs/lua-api.md#get_layoutdesk)) instead.

### Hyprland IPC events

The plugin adds an event to the [Hyprland event socket](https://wiki.hyprland.org/IPC/#xdg_runtime_dirhyprhissocket2sock).

| Event | description                  | parameters | example                                                       |
| ----- | ---------------------------- | ---------- | ------------------------------------------------------------- |
| vdesk | The active vdesk has changed | vdesk id   | When you switch from vdesk 1 to vdesk 2, `vdesk 2` is emitted |

With the Lua config, you can also subscribe to the [`virtual_desktops.vdesk_changed`](docs/lua-api.md#virtual_desktopsvdesk_changed) event with `hl.on`.

---

<br>

## Configuration values

The plugin's options go in `hl.config({ plugin = { virtual_desktops = { ... } } })` (see the [example config](#example-config)):

| Name            | description                                                                                                                                                                                                    | type                         | example                                          |
| --------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------- | ------------------------------------------------ |
| names           | maps vdesk IDs to names                                                                                                                                                                                        | map[int:string], see below   | `names = 1:coding, 2:internet, 3:mail and chats` |
| cycleworkspaces | if set to 1 and switching to the currently active vdesk, workspaces will be swapped between your monitors (see [swapactiveworkspaces](https://wiki.hyprland.org/Configuring/Dispatchers/#list-of-dispatchers)) | `0` or `1`                   | `cycleworkspaces = 1`                            |
| cycle_populated_only | if set to 1, `nextdesk`/`prevdesk` and `movetonextdesk`/`movetoprevdesk` skip vdesks that have no windows (unless used with `create`). The active vdesk is always reachable. Defaults to 0 (go through all visited vdesks). Each call can override it with the `populated` option | `0` or `1`                   | `cycle_populated_only = 1`                            |
| rememberlayout  | chooses how layouts should be remembered (see [Layouts](#layouts)), defaults to `size`; any other value shows an error and uses `size`. Read once, when the plugin loads | `none`, `size` or `monitors` | `rememberlayout = size`                                |
| notifyinit      | chooses whether to display the startup notification, defaults to 1                                                                                                                                             | `0` or `1`                   | `notifyinit = 0`                                 |
| verbose_logging | whether to log more details, defaults to 0                                                                                                                                                                      | `0` or `1`                   | `verbose_logging = 0`                            |
| monitor_order   | comma-separated list of monitors in desired order (left to right)                                                                                                                                              | `string`, see below          | `monitor_order = DP-2, DP-1, DP-3`               |

- `names` maps vdesk IDs to names (see [vdesk ids and names](#vdesk-ids-and-names)). You can also name vdesks with a Lua table, using [`set_names`](docs/lua-api.md#set_namesnames).
- `cycleworkspaces` **doesn't work with more than 2 monitors yet**. If you need it, pull requests are welcome!
- `monitor_order` sets the order of your monitors (e.g. left to right), so each vdesk's workspaces are laid out on them consistently. If unset, Hyprland's own monitor order is used.

<br>

### Example config

```lua
hl.config({
    plugin = {
        ["virtual_desktops"] = {
            names = "1:coding, 2:internet, 3:mail and chats",
            cycleworkspaces = 0,
            rememberlayout = "size",
            notifyinit = 1,
            verbose_logging = 1,
            monitor_order = "DP-2, DP-1, DP-3",
        },
    }
})
```

For `hyprland.conf` (Hyprland before 0.57), see its [example config](docs/hyprlang.md#example-config).

---

<br>

## Layouts

A vdesk remembers which workspace you had on which monitor, even across monitor disconnects/reconnects. The [`rememberlayout`](#configuration-values) option chooses how. See [Workspaces and layouts](docs/workspaces-and-layouts.md#layouts) for how this works, with examples.

---

<br>

## Integration

### waybar-vd

A Waybar CFFI module, written in Rust, that shows your virtual desktops in the bar. It follows vdesk changes through Hyprland's IPC socket, and you can click a vdesk to switch to it.

**Repository**: [waybar-vd](https://github.com/givani30/waybar-vd)

### noctalia-virtual-desktops

A noctalia plugin that shows your virtual desktops in the bar, like noctalia's own workspace widget.

**Repository**: [noctalia-virtual-desktops](https://github.com/AbaoFromCUG/noctalia-virtual-desktops)

---

<br>

## Help, Hyprland is being weird!

Sometimes, disconnecting or reconnecting monitors leaves weird artifacts behind. Try running `hyprctl reload`.

### It's actually the plugin 😱

If the plugin itself is behaving oddly, you can always reset the layouts with [`hl.plugin.virtual_desktops.vdeskreset()`](docs/lua-api.md#vdeskresetdesk). From a terminal:

```bash
hyprctl eval "hl.plugin.virtual_desktops.vdeskreset()"
```

If that doesn't help, please open an issue. For questions about the original plugin, there's also its [Matrix room](https://matrix.to/#/#hypr-virtual-desktops:matrix.org).

---

<br>

## Credits

- [levnikmyskin](https://github.com/levnikmyskin), who wrote the [original plugin](https://github.com/levnikmyskin/hyprland-virtual-desktops) this version is based on.
- [split-monitor-workspaces](https://github.com/Duckonaut/split-monitor-workspaces/), from which the original plugin borrowed the Makefile and the general idea of how to write Hyprland plugins.
