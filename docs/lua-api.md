# Lua API

[← Back to the README](../README.md)

---

If you are using the Lua configuration format (`hyprland.lua`, Hyprland 0.57+), the plugin exposes its functions under the `hl.plugin.virtual_desktops` namespace.

You call them directly, usually from keybind callbacks:

```lua
local vd = hl.plugin.virtual_desktops

hl.bind("SUPER + 2", function() vd.vdesk(2) end)
hl.bind("CTRL + ALT + Right", function() vd.nextdesk({ create = true }) end)
```

The examples below use `vd` as a short name for `hl.plugin.virtual_desktops`. A complete keybind setup is in the [binding example](#lua-binding-example).

## Contents

- [Lua functions](#lua-functions): every function at a glance
  - [Conventions](#conventions): arguments and return values
- [Switching vdesks](#switching-vdesks-1): [`vdesk`](#vdeskdesk) · [`lastdesk`](#lastdeskopts) · [`nextdesk`](#nextdeskopts) · [`prevdesk`](#prevdeskopts)
- [Moving windows](#moving-windows-1): [`movetodesk`](#movetodeskdesk-opts) · [`movetolastdesk`](#movetolastdeskopts) · [`movetonextdesk`](#movetonextdeskopts) · [`movetoprevdesk`](#movetoprevdeskopts)
- [Querying state](#querying-state-1): [`get_active_vdesk`](#get_active_vdesk) · [`get_last_vdesk`](#get_last_vdesk) · [`get_vdesk`](#get_vdeskdesk) · [`get_vdesks`](#get_vdesks) · [`get_layout`](#get_layoutdesk) · [`get_windows`](#get_windowsdesk) · [`get_monitors`](#get_monitors) · [`get_config`](#get_config) · [`get_version`](#get_version) · [vdesk table](#vdesk-table) · [layout table](#layout-table)
- [Configuration](#configuration-1): [`set_names`](#set_namesnames) · [`get_names`](#get_names) · [`stickyrule`](#stickyrulerule) · [`get_stickyrules`](#get_stickyrules) · [`vdeskreset`](#vdeskresetdesk)
- [Events](#events): [`virtual_desktops.vdesk_changed`](#virtual_desktopsvdesk_changed)
- [Deprecated functions](#deprecated-functions)
- [Lua binding example](#lua-binding-example)

<br>

## Lua functions

---

Arguments marked with `?` are optional. 

See [Conventions](#conventions) for what `desk`, `opts` and `window` accept and for return values.

<br>

### **[Switching vdesks](#switching-vdesks-1)**
| Function | Description |
| -------- | ----------- |
| [`vdesk(desk)`](#vdeskdesk) | Switch to a vdesk |
| [`lastdesk(opts?)`](#lastdeskopts) | Switch to the last visited vdesk |
| [`nextdesk(opts?)`](#nextdeskopts) | Switch to the next vdesk |
| [`prevdesk(opts?)`](#prevdeskopts) | Switch to the previous vdesk |

### **[Moving windows](#moving-windows-1)**
| Function | Description |
| -------- | ----------- |
| [`movetodesk(desk, opts?)`](#movetodeskdesk-opts) | Move a window to a vdesk |
| [`movetolastdesk(opts?)`](#movetolastdeskopts) | Move a window to the last visited vdesk |
| [`movetonextdesk(opts?)`](#movetonextdeskopts) | Move a window to the next vdesk |
| [`movetoprevdesk(opts?)`](#movetoprevdeskopts) | Move a window to the previous vdesk |

### **[Querying state](#querying-state-1)**
| Function | Description |
| -------- | ----------- |
| [`get_active_vdesk()`](#get_active_vdesk) | The active vdesk |
| [`get_last_vdesk()`](#get_last_vdesk) | The last visited vdesk |
| [`get_vdesk(desk)`](#get_vdeskdesk) | A vdesk by id or name |
| [`get_vdesks()`](#get_vdesks) | Every vdesk |
| [`get_layout(desk?)`](#get_layoutdesk) | Which workspace a vdesk shows on which monitor |
| [`get_windows(desk?)`](#get_windowsdesk) | The windows on a vdesk |
| [`get_monitors()`](#get_monitors) | The monitors, in the order vdesks are laid out on them |
| [`get_config()`](#get_config) | The plugin options in effect |
| [`get_version()`](#get_version) | The plugin's version |

### **[Configuration](#configuration-1)**
| Function | Description |
| -------- | ----------- |
| [`set_names(names)`](#set_namesnames) | Name vdesks |
| [`get_names()`](#get_names) | The vdesk names |
| [`stickyrule(rule)`](#stickyrulerule) | Keep matching windows on a vdesk |
| [`get_stickyrules()`](#get_stickyrules) | The registered sticky rules |
| [`vdeskreset(desk?)`](#vdeskresetdesk) | Reset vdesk layouts |

| [Event](#events) | Description |
| ----- | ----------- |
| [`virtual_desktops.vdesk_changed`](#virtual_desktopsvdesk_changed) | The active vdesk changed |

Older function names still work, see [Deprecated functions](#deprecated-functions).

<br>
<br>

### Conventions

- **`desk`** arguments accept a vdesk **id** (`2`, from 1 to 100000) or **name** (`"coding"`). A name that isn't configured (with [`names`](../README.md#configuration-values) or [`set_names`](#set_namesnames)) gets the next free id, and the plugin remembers that association.
- **`opts`** arguments are optional tables of named options. Every option can be left out to use its default.
- **`window`** options take a Hyprland window selector string, the same as in Hyprland's own dispatchers (e.g. `"class:^(kitty)$"`, `"title:thunderbird"`, `"pid:1234"`). When left out, the focused window is used.
- **Actions** (switching, moving, configuration) return `true` on success, or `false, message` when nothing could be done (e.g. there is no window to move) or an argument is malformed. Errors are also written to the Hyprland log. They are never raised, so a mistake can't abort the rest of your config:

  ```lua
  local ok, err = vd.movetodesk(3)
  if not ok then hl.notification.create({ text = err, duration = 3000 }) end
  ```
- **Plugins load after Hyprland first reads your config.** On that first pass `hl.plugin.virtual_desktops` doesn't exist yet, so wrap code that runs at config time (not inside keybind callbacks) in `if hl.plugin.virtual_desktops then ... end`. The plugin reloads the config once it's loaded, so the code then runs. Don't guard `hl.plugin.load` itself, though: it must run on every pass, or Hyprland gets stuck loading and unloading the plugin (see [Loading order](../README.md#loading-order-with-the-lua-config)).

<br>

---

<br>

## Switching vdesks

---

### `vdesk(desk)`

Switch to `desk`, creating it if it doesn't exist.

Switching to the vdesk you are already on swaps workspaces between your monitors if [`cycleworkspaces`](../README.md#configuration-values) is enabled.

#### Parameters

| Name | Type | Description |
| ---- | ---- | ----------- |
| `desk` | integer or string | vdesk id or name |

#### Example usage

```lua
vd.vdesk(2)
vd.vdesk("coding")
```

<br>
<br>

### `lastdesk(opts?)`

Switch back to the last visited vdesk. Returns `false, message` if you haven't switched vdesks yet.

#### Options

| Option | Type | Default | Description |
| ------ | ---- | ------- | ----------- |
| `populated` | boolean | `false` | Skip vdesks that have no windows: go to the most recently visited vdesk that has windows. Returns `false, message` if there is none. |

#### Example usage

```lua
hl.bind("SUPER + Tab", function() vd.lastdesk() end)
hl.bind("SUPER + SHIFT + Tab", function() vd.lastdesk({ populated = true }) end)
```

<br>
<br>

### `nextdesk(opts?)`

Switch to the next vdesk.

#### Options

| Option | Type | Default | Description |
| ------ | ---- | ------- | ----------- |
| `step` | integer ≥ 1 | `1` | How many vdesks to move by. |
| `cycle` | boolean | `false` | Wrap around at the ends: after the last vdesk comes the first one, and before the first one comes the last one. Without it, the move stops at the first/last vdesk. |
| `create` | boolean | `false` | Count vdesks by id (1, 2, 3, ...), creating the ones that don't exist yet. Without it, only vdesks that already exist are visited. |
| `populated` | boolean | [`cycle_populated_only`](../README.md#configuration-values) | Skip existing vdesks that have no windows (the active vdesk is always reachable). `create` counts by id instead, so it ignores this, except when [`prevdesk`](#prevdeskopts) wraps from vdesk 1. |
| `max` | integer ≥ 1 | none | The highest vdesk id to go to. With `create`, the move stops at vdesk `max` instead of creating vdesk `max + 1`, or wraps to vdesk 1 if `cycle` is set. Without `create`, existing vdesks above `max` are skipped. |

How the options combine:

- `nextdesk({ create = true })` never reaches an end, so `cycle` changes nothing there. On vdesk 1, `nextdesk({ create = true, step = 5 })` goes to vdesk 6.
- `max` gives `create` an end: on vdesk 10, `nextdesk({ create = true, max = 10 })` stays on vdesk 10, and `nextdesk({ create = true, max = 10, cycle = true })` goes to vdesk 1. With `step`, wrapping counts on from vdesk 1: on vdesk 8, `{ create = true, max = 10, step = 3, cycle = true }` goes to vdesk 1.
- If you are already on a vdesk above `max` (e.g. you switched there with [`vdesk`](#vdeskdesk)), moving up stays put, or goes to vdesk 1 with `cycle`; moving down goes back into range.
- Without `create`, `step` counts existing vdesks: with vdesks 1, 2 and 5, `nextdesk({ step = 2 })` from vdesk 1 goes to vdesk 5.

#### Example usage

```lua
vd.nextdesk()                  -- next existing vdesk, stop at the last one
vd.nextdesk({ cycle = true })  -- next existing vdesk, wrap to the first one
vd.nextdesk({ create = true }) -- vdesk id + 1, creating it if needed
vd.nextdesk({ step = 3 })      -- skip ahead three vdesks
vd.nextdesk({ cycle = true, populated = true }) -- next vdesk that has windows

-- vdesk id + 1, creating it if needed, but never past vdesk 10:
vd.nextdesk({ create = true, max = 10 })                -- stop at vdesk 10
vd.nextdesk({ create = true, max = 10, cycle = true })  -- after vdesk 10, go to vdesk 1
```

<br>
<br>

### `prevdesk(opts?)`

Switch to the previous vdesk.

#### Options

Same as [`nextdesk`](#nextdeskopts): `step`, `cycle`, `create`, `populated` and `max`. Going back, `create` stops at vdesk 1; with `cycle = true` as well, going back from vdesk 1 wraps to the last existing vdesk (the last one with windows if `populated` is set), or to vdesk `max` if it is set.

#### Example usage

```lua
vd.prevdesk()                               -- previous existing vdesk, stop at the first one
vd.prevdesk({ cycle = true })               -- previous existing vdesk, wrap to the last one
vd.prevdesk({ create = true, cycle = true }) -- vdesk id - 1, wrap to the last vdesk from vdesk 1
vd.prevdesk({ create = true, max = 10, cycle = true }) -- vdesk id - 1, wrap to vdesk 10 from vdesk 1
```


---

<br>
<br>

## Moving windows

---

### `movetodesk(desk, opts?)`

Move a window to `desk` (created if it doesn't exist).

The window goes to the target vdesk's workspace on the window's current monitor (or the vdesk's first workspace if it has none there). This is the same for all the move functions.

#### Parameters

| Name | Type | Description |
| ---- | ---- | ----------- |
| `desk` | integer or string | vdesk id or name |

#### Options

| Option | Type | Default | Description |
| ------ | ---- | ------- | ----------- |
| `window` | string | focused window | Window selector of the window to move. |
| `follow` | boolean | `true` | Switch to the target vdesk after moving the window. `false` moves the window "silently". |

#### Example usage

```lua
vd.movetodesk(3)                                       -- move the focused window to vdesk 3, and follow it
vd.movetodesk("mail", { follow = false })              -- move it to vdesk "mail", stay where you are
vd.movetodesk(2, { window = "class:^(thunderbird)$" }) -- move another window
```

<br>
<br>

### `movetolastdesk(opts?)`

Move a window to the last visited vdesk. Returns `false, message` if you haven't switched vdesks yet.

#### Options

`window` and `follow`, as for [`movetodesk`](#movetodeskdesk-opts).

#### Example usage

```lua
vd.movetolastdesk()                    -- move the focused window back, and follow it
vd.movetolastdesk({ follow = false })
```

<br>
<br>

### `movetonextdesk(opts?)`

Move a window to the next vdesk.

#### Options

`window` and `follow` as for [`movetodesk`](#movetodeskdesk-opts), plus `step`, `cycle`, `create`, `populated` and `max` as for [`nextdesk`](#nextdeskopts).

#### Example usage

```lua
vd.movetonextdesk()                                  -- next existing vdesk, and follow the window
vd.movetonextdesk({ create = true, follow = false }) -- push the window to the next vdesk id, stay here
vd.movetonextdesk({ create = true, max = 10, cycle = true }) -- same as nextdesk with max: after vdesk 10 comes vdesk 1
```

<br>
<br>

### `movetoprevdesk(opts?)`

Move a window to the previous vdesk.

#### Options

Same as [`movetonextdesk`](#movetonextdeskopts).

#### Example usage

```lua
vd.movetoprevdesk({ cycle = true })
```

---

<br>
<br>

## Querying state

---

### `get_active_vdesk()`

Returns the active vdesk, as a [vdesk table](#vdesk-table).

#### Example usage

```lua
local desk = vd.get_active_vdesk()
print(desk.id, desk.name, desk.windows)
```

<br>
<br>

### `get_last_vdesk()`

Returns the last visited vdesk (where [`lastdesk()`](#lastdeskopts) would take you), as a [vdesk table](#vdesk-table), or `nil` if you haven't switched vdesks yet.

#### Example usage

```lua
local last = vd.get_last_vdesk()
if last then print("back to " .. last.name) end
```

<br>
<br>

### `get_vdesk(desk)`

Returns the vdesk `desk` as a [vdesk table](#vdesk-table), or `nil` if it doesn't exist. Unlike the actions, this never creates a vdesk.

#### Parameters

| Name | Type | Description |
| ---- | ---- | ----------- |
| `desk` | integer or string | vdesk id or name |

#### Example usage

```lua
local mail = vd.get_vdesk("mail")
if mail and mail.populated then print(mail.windows .. " windows on mail") end
```

<br>
<br>

### `get_vdesks()`

Returns a list of every vdesk (visited, or configured with `names`/`set_names`) as [vdesk tables](#vdesk-table), sorted by id. Same information as `hyprctl printstate`.

#### Example usage

```lua
for _, d in ipairs(vd.get_vdesks()) do
    print(d.id, d.name, d.active and "(active)" or "", table.concat(d.workspaces, ","))
end
```

<br>
<br>

### `get_layout(desk?)`

Returns the layout (which workspace is shown on which monitor) of `desk`, or of the active vdesk if `desk` is left out, as a [layout table](#layout-table). Returns `nil` if the vdesk doesn't exist. Same information as `hyprctl printlayout`.

#### Parameters

| Name | Type | Description |
| ---- | ---- | ----------- |
| `desk` | integer or string, optional | vdesk id or name (default: the active vdesk) |

#### Example usage

```lua
for _, m in ipairs(vd.get_layout().monitors) do
    print(m.name, "shows workspace", m.workspace)
end
```

<br>
<br>

### `get_windows(desk?)`

Returns the windows on `desk`, or on the active vdesk if `desk` is left out, as a list of window tables. Returns an empty list if the vdesk doesn't exist. Windows on special and named workspaces aren't on any vdesk, so they are never listed.

#### Parameters

| Name | Type | Description |
| ---- | ---- | ----------- |
| `desk` | integer or string, optional | vdesk id or name |

#### Window table

| Field | Type | Description |
| ----- | ---- | ----------- |
| `address` | string | The window's address, as in `hyprctl clients` (e.g. `"0x55c2327734e0"`). Use `"address:" .. w.address` as a `window` selector. |
| `class` | string | The window's class (app id) |
| `title` | string | The window's title |
| `initial_class` | string | The class the window opened with |
| `initial_title` | string | The title the window opened with |
| `workspace` | integer | The workspace the window is on |
| `monitor` | string | The monitor the window is on (e.g. `"DP-1"`) |
| `pid` | integer | The window's process id |
| `floating` | boolean | Whether the window is floating |
| `focused` | boolean | Whether the window has focus |

#### Example usage

```lua
-- list the windows on the "mail" vdesk
for _, w in ipairs(vd.get_windows("mail")) do
    print(w.class, w.title)
end

-- move every window of the active vdesk to vdesk 5
for _, w in ipairs(vd.get_windows()) do
    vd.movetodesk(5, { window = "address:" .. w.address, follow = false })
end
```

<br>
<br>

### `get_monitors()`

Returns the monitors the plugin manages, in the order it lays vdesks out on them: the first entry is "screen 1" (see [It's just workspaces, really](../README.md#its-just-workspaces-really)). The order follows [`monitor_order`](../README.md#configuration-values), so this is the way to check that `monitor_order` matched your monitor names. Disabled monitors and `HEADLESS-1` are left out.

#### Monitor table

| Field | Type | Description |
| ----- | ---- | ----------- |
| `name` | string | Connector name, e.g. `"DP-1"` (what `monitor_order` uses) |
| `description` | string | Monitor description, the key layouts are remembered by (the name if there is none) |
| `id` | integer | Hyprland's monitor id |
| `workspace` | integer | The workspace shown on it |
| `focused` | boolean | Whether it is the focused monitor |

#### Example usage

```lua
for i, m in ipairs(vd.get_monitors()) do
    print("screen " .. i .. ": " .. m.name .. " (" .. m.description .. ")")
end
```

<br>
<br>

### `get_config()`

Returns the plugin's [configuration values](../README.md#configuration-values) as the plugin uses them. Most come straight from your config, but `rememberlayout` is read once, when the plugin loads, so this shows the value in effect even after you changed it in your config.

#### Fields

| Field | Type | Description |
| ----- | ---- | ----------- |
| `names` | string or `nil` | The `names` value, `nil` if not set. Names given with [`set_names`](#set_namesnames) are not included: use [`get_names`](#get_names) for every name |
| `cycleworkspaces` | boolean | |
| `cycle_populated_only` | boolean | |
| `rememberlayout` | string | `"none"`, `"size"` or `"monitors"`: the value in effect |
| `notifyinit` | boolean | |
| `verbose_logging` | boolean | |
| `monitor_order` | string or `nil` | The `monitor_order` value, `nil` if not set |

#### Example usage

```lua
local c = vd.get_config()
print("remembering layouts by " .. c.rememberlayout)
```

<br>
<br>

### `get_version()`

Returns the plugin's version as a table: `{ major = 2, minor = 3, patch = 0, string = "2.3.0" }`. The same version is shown by `hyprctl plugin list`.

Versions before 2.3.0 don't have this function, so check that it exists first. That also tells you you're on 2.3.0 or newer.

#### Example usage

```lua
local function at_least(major, minor)
    if not vd.get_version then return false end -- before 2.3.0
    local v = vd.get_version()
    return v.major > major or (v.major == major and v.minor >= minor)
end

if at_least(2, 3) then
    vd.stickyrule({ match = { class = "^(discord)$" }, desk = "chat", follow = false })
end
```

<br>
<br>

### vdesk table

Returned by [`get_active_vdesk`](#get_active_vdesk), [`get_last_vdesk`](#get_last_vdesk), [`get_vdesk`](#get_vdeskdesk) and [`get_vdesks`](#get_vdesks).

| Field | Type | Description |
| ----- | ---- | ----------- |
| `id` | integer | vdesk id |
| `name` | string | vdesk name (the id as a string if no name is configured) |
| `active` | boolean | whether this is the active vdesk |
| `populated` | boolean | whether any of its workspaces has windows |
| `windows` | integer | number of windows on its workspaces |
| `workspaces` | list of integers | ids of its workspaces, sorted (empty for vdesks that were never visited) |

<br>
<br>

### layout table

Returned by [`get_layout`](#get_layoutdesk). It has the fields `id` and `name` (of the vdesk) and `monitors`, a list sorted by workspace id where every entry has:

| Field | Type | Description |
| ----- | ---- | ----------- |
| `name` | string | monitor connector name (e.g. `DP-1`), or its description if the monitor is not connected right now |
| `description` | string | the monitor description the layout is stored under |
| `id` | integer | Hyprland monitor id, `-1` if the monitor is not connected right now |
| `workspace` | integer | workspace shown on that monitor on this vdesk |


---

<br>
<br>

## Configuration

---

### `set_names(names)`

Name vdesks. Hyprland config values can only hold plain values, so `names` stays a string inside `hl.config`; `set_names` lets you use a table instead.

#### Parameters

| Name | Type | Description |
| ---- | ---- | ----------- |
| `names` | table | vdesk ids (integers ≥ 1) as keys, non-empty names as values. A list works too: position = vdesk id. |

- A name can't be given to two vdesks.
- A name can't be a number: `"2"` always means vdesk id 2.
- `set_names` adds to the [`names`](../README.md#configuration-values) config value; when both name the same vdesk, `set_names` wins. You can call it several times.
- Changed names apply on config reload. A name you *remove* (here or from `names`) is dropped on reload too, and that vdesk goes back to being called by its id. Names given on the fly (e.g. `vdesk("coding")`) are kept until Hyprland restarts.

#### Example usage

```lua
if vd then
    vd.set_names({ [1] = "coding", [2] = "internet", [3] = "mail and chats" })
    -- the same, as a list:
    vd.set_names({ "coding", "internet", "mail and chats" })
end
```

<br>
<br>

### `get_names()`

Returns the vdesk names as a table mapping vdesk ids to names: the same shape [`set_names`](#set_namesnames) takes. It includes names from `names`, from `set_names`, and names you used on the fly (e.g. `vdesk("coding")`). vdesks without a name (just called by their id) are left out, so with no names set it returns an empty table. To list every vdesk with its name, use [`get_vdesks`](#get_vdesks).

#### Example usage

```lua
for id, name in pairs(vd.get_names()) do
    print(id, name)
end

-- show your named vdesks
hl.bind("SUPER + N", function()
    local list = {}
    for id, name in pairs(vd.get_names()) do
        table.insert(list, id .. ": " .. name)
    end
    table.sort(list)
    hl.notification.create({ text = table.concat(list, "\n"), duration = 3000 })
end)
```

Called while your config is being read, this may not include the `names` config value yet: the plugin reads it once the config is done. Names from `set_names` calls earlier in your config are always included.

<br>
<br>

### `stickyrule(rule)`

Register a [sticky rule](../README.md#sticky-rules): matching windows are moved to the rule's vdesk when they open, and every time a monitor is connected or disconnected. When a matching window opens, the plugin also switches you to the rule's vdesk, unless `follow = false`. Rules are cleared and registered again on every config reload.

#### Parameters

| Name | Type | Description |
| ---- | ---- | ----------- |
| `rule` | table or string | A table with the options below, or the keyword syntax as a string: `"window,vdesk"` |

#### Options

| Option | Type | Description |
| ------ | ---- | ----------- |
| `match` | table | What the window must match, like `hl.window_rule`'s `match`. Keys: `class`, `title`, `initial_class`, `initial_title`; values are regexes in [RE2 syntax](https://github.com/google/re2/wiki/Syntax), the same as Hyprland's window rules (no lookarounds or backreferences). A value matches anywhere in the window's property: anchor it with `^...$` to match the whole of it. An invalid regex makes `stickyrule` return `false, message`. With several keys, the window must match **all** of them. At least one key is required. |
| `desk` | integer or string | The vdesk (id or name) to keep the window on. Required. |
| `follow` | boolean | Switch to `desk` when a matching window opens. Default `true`. Set it to `false` for apps that start in the background (chat apps, launchers at login), so they don't pull you away from what you're doing. Focusing the window yourself later still takes you to its vdesk. Rules given as a string always follow. |

#### Example usage

```lua
if vd then
    vd.stickyrule({ match = { class = "^(kittysticky)$" }, desk = 3 })
    vd.stickyrule({ match = { title = "thunderbird" }, desk = "mail" })
    -- several conditions: only Steam's main window, not its popups
    vd.stickyrule({ match = { class = "^(steam)$", title = "^Steam$" }, desk = "games" })
    -- move Discord to "chat" when it starts, but stay where you are
    vd.stickyrule({ match = { class = "^(discord)$" }, desk = "chat", follow = false })
    -- keyword syntax
    vd.stickyrule("class:^(kittysticky)$,3")
end
```

<br>
<br>

### `get_stickyrules()`

Returns the registered sticky rules, in the order they were registered, each in the same table shape [`stickyrule`](#stickyrulerule) takes: `{ match = { class = ..., title = ..., ... }, desk = id, follow = true/false }`. Rules registered with the keyword string are returned in that table form too, and `desk` is always the vdesk id. Handy for checking that your rules were registered the way you meant them to be.

#### Example usage

```lua
for i, rule in ipairs(vd.get_stickyrules()) do
    local conditions = {}
    for key, regex in pairs(rule.match) do
        table.insert(conditions, key .. " ~ " .. regex)
    end
    print(i, "vdesk " .. rule.desk, table.concat(conditions, ", "))
end
```

<br>
<br>

### `vdeskreset(desk?)`

Reset the layout of `desk`, or of every vdesk if `desk` is left out (see [Layouts](workspaces-and-layouts.md#layouts)). Useful when the plugin gets into a weird state. Returns `false, message` if `desk` doesn't exist.

#### Parameters

| Name | Type | Description |
| ---- | ---- | ----------- |
| `desk` | integer or string, optional | vdesk id or name (default: every vdesk) |

#### Example usage

```lua
vd.vdeskreset()   -- every vdesk
vd.vdeskreset(2)
```

From a terminal: `hyprctl eval "hl.plugin.virtual_desktops.vdeskreset()"`.

---

<br>
<br>

## Events

---

### `virtual_desktops.vdesk_changed`

An event for Hyprland's `hl.on`, emitted after the active vdesk changed, however that happened (a keybind, `hyprctl`, a [focus change](workspaces-and-layouts.md#focusing-a-workspace-of-another-vdesk), a sticky rule, ...). It is not emitted when you "switch" to the vdesk you are already on.

Outside of Lua, the same change is also sent as the `vdesk` [IPC event](../README.md#hyprland-ipc-events).

#### Callback arguments

| Name | Type | Description |
| ---- | ---- | ----------- |
| `id` | integer | id of the new active vdesk |
| `name` | string | name of the new active vdesk |
| `previous` | integer | id of the vdesk you came from |

#### Example usage

Subscribe inside the `if` guard (see [Conventions](#conventions)). Use the query functions inside the callback for more details:

```lua
if vd then
    hl.on("virtual_desktops.vdesk_changed", function(id, name, previous)
        hl.notification.create({ text = "vdesk " .. name .. " (" .. vd.get_vdesk(id).windows .. " windows)", duration = 1000 })
    end)
end
```

---

<br>
<br>

## Deprecated functions

---

These still work, so existing configs don't break, but they are replaced by options on the functions above:

| Deprecated | Use instead |
| ---------- | ----------- |
| `cyclevdesks()` | [`nextdesk({ cycle = true })`](#nextdeskopts) |
| `backcyclevdesks()` | [`prevdesk({ cycle = true })`](#prevdeskopts) |
| `movetodesksilent(desk, opts?)` | [`movetodesk(desk, { follow = false })`](#movetodeskdesk-opts) |
| `movetolastdesksilent(opts?)` | [`movetolastdesk({ follow = false })`](#movetolastdeskopts) |
| `movetonextdesksilent(opts?)` | [`movetonextdesk({ follow = false })`](#movetonextdeskopts) |
| `movetoprevdesksilent(opts?)` | [`movetoprevdesk({ follow = false })`](#movetoprevdeskopts) |

The string arguments of the old hyprctl dispatchers (from before Hyprland 0.57) are also still accepted, e.g. `movetodesk("2,title:kitty")`, `movetolastdesk("title:kitty")` or `movetonextdesk("1,title:kitty")`.

---

<br>

## Lua binding example

---

```lua
local vd = hl.plugin.virtual_desktops

for i = 1, 9 do
    -- Switch to vdesk i
    hl.bind("SUPER + " .. i, function() vd.vdesk(i) end, { description = "Switch to vdesk " .. i })
    -- Move the focused window to vdesk i, and follow it
    hl.bind("SUPER + SHIFT + " .. i, function() vd.movetodesk(i) end, { description = "Move window to vdesk " .. i })
    -- Move the focused window to vdesk i, but stay here
    hl.bind("SUPER + CTRL + " .. i, function() vd.movetodesk(i, { follow = false }) end, { description = "Move window to vdesk " .. i .. " silently" })
end

hl.bind("CTRL + ALT + Left", function() vd.prevdesk({ cycle = true }) end, { description = "Previous vdesk" })
hl.bind("CTRL + ALT + Right", function() vd.nextdesk({ create = true }) end, { description = "Next vdesk (create it if needed)" })
hl.bind("SUPER + Tab", function() vd.lastdesk() end, { description = "Last visited vdesk" })

hl.bind("CTRL + ALT + SHIFT + Left", function() vd.movetoprevdesk({ cycle = true }) end, { description = "Move window to previous vdesk" })
hl.bind("CTRL + ALT + SHIFT + Right", function() vd.movetonextdesk({ create = true }) end, { description = "Move window to next vdesk" })
```
