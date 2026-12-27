# Workspaces and layouts

[← Back to the README](../README.md)

How vdesks map onto Hyprland workspaces, and how the plugin remembers which workspace goes on which monitor.

- [Mix with Hyprland native workspaces](#mix-with-hyprland-native-workspaces)
- [Focusing a workspace of another vdesk](#focusing-a-workspace-of-another-vdesk)
- [Layouts](#layouts)

## Mix with Hyprland native workspaces

You can use `vdesk n`, even if you have
no secondary screen connected at the moment (the behaviour would be identical to native workspaces). Also, I would REMOVE
any workspace related configuration, such as `wsbind`. If you want to leverage [workspace-specific rules](https://wiki.hyprland.org/Configuring/Workspace-Rules/), you can: workspaces are always assigned
to the same vdesk given the same number of monitors, unless you focus (e.g. with hyprctl) another workspace (see [Layouts](#layouts)). For instance:

- Given two monitors:
  - vdesk 1 has workspaces 1 and 2;
  - vdesk 2 has workspaces 3 and 4, and so on;
- Given three monitors:
  - vdesk 1 has workspaces 1, 2 and 3;
  - vdesk 2 has workspaces 4, 5 and 6, and so on.
- Given four monitors...

The vdesk a workspace will end up to is easily computed by doing `ceil(workspace_id / n_monitors)`. You know where I'm going with this one...you can easily script it.

## Focusing a workspace of another vdesk

A workspace belongs to exactly one vdesk. When a workspace that belongs to another vdesk shows up on your focused monitor, the plugin switches to that vdesk, so all your monitors stay on the same vdesk. This happens, for example, when:

- an app asks for focus (e.g. you launch Steam again while it is already open on vdesk 1, a link opens in a browser that lives on another vdesk, ...), with Hyprland's `misc:focus_on_activate` enabled;
- you focus a window on another vdesk (e.g. with `focuswindow`), or switch to one of its workspaces with Hyprland's own `workspace` dispatcher.

`lastdesk` takes you back to where you were. Workspaces that don't belong to any vdesk yet (e.g. workspace 20 when you only use a few vdesks) are instead added to the active vdesk, see [Layouts](#layouts).

## Layouts

Version 2.0 of this plugin introduced the concept of a _layout_, with the meaning of "a specific combination of workspaces on a (more or less) specific combination of monitors".
In other words, `virtual-desktops` remembers if you focused another workspace on your vdesk, even if you switch to another vdesk and then come back to this one

### Example

Say you have 2 monitors A and B, and you're on vdesk 1:

- On monitor A you have workspace 1, and on monitor B you have workspace 2;
- Now, say you focus workspace 10 with Hyprland's `workspace` dispatcher on monitor B.
- If you switch to vdesk 2 and back to vdesk 1, you will see workspace 10 on monitor B instead of workspace 2.

**Notice** that this only works with workspaces that don't belong to another vdesk yet. Focusing e.g. workspace 4 while vdesk 2 exists switches to vdesk 2 instead (see [Focusing a workspace of another vdesk](#focusing-a-workspace-of-another-vdesk)).

### Layouts are cached and restored if you disconnect/reconnect monitors

Internally, every vdesk will cache all the previous layouts. Once a monitor is connected/disconnected, the plugin will try to look for a previously existing layout for this configuration
and it will apply it.

#### Example

Continuing from the previous example, say you now disconnect monitor B and then you reconnect it, while being on vdesk 1:

- the previous layout will be matched and you will get back workspace 1 on monitor A and workspace 10 on monitor B.

This would work also if instead of disconnecting and reconnecting monitor B, you connected a third monitor C and then disconnect it.

### Choosing how to remember, or choosing to forget

Version 2.0 also introduced the `rememberlayout` config option: with this option, we can choose if we want to match a layout by number of monitors (`size`) or by unique monitor descriptions (`monitors`). There is also the third and final option to not remember layouts at all (`none`).

#### Example

Continuing from the previous example. Say we now disconnect monitor B and connect monitor C: our connected monitors are A and C.

- if `rememberlayout = size` (the default), the existing layout will still be matched, we will have workspace 1 on monitor A, workspace 10 on monitor C;
- if `rememberlayout = monitors`, a new layout will be created with defaults: workspace 1 on monitor A, workspace 2 on monitor C;
- if `rememberlayout = none`, same as above.

If we now disconnect monitor C and reconnect monitor B: our connected monitors are A and B.

- if `rememberlayout = size` (the default), the existing layout will be matched, we will have workspace 1 on monitor A, workspace 10 on monitor B;
- if `rememberlayout = monitors`, the existing layout will be matched, we will have workspace 1 on monitor A, workspace 10 on monitor B;
- if `rememberlayout = none`, a new layout will be created with defaults: workspace 1 on monitor A, workspace 2 on monitor C.
