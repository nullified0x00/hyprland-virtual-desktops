#pragma once
#include <plugins/PluginAPI.hpp>
#include <string>
#include <unordered_map>

// The operations behind the Lua API (hl.plugin.virtual_desktops.*).
namespace Actions {
    // Switch to `desk` (id or name). Switching to the active vdesk cycles
    // workspaces between monitors if `cycleworkspaces` is enabled.
    SDispatchResult switchDesk(const std::string& desk);
    // Switch to the last visited vdesk (with `populated`, the last visited one that has windows).
    SDispatchResult lastDesk(bool populated = false);
    // See VirtualDeskManager::relativeDeskId for `cycle`/`create`/`populated`/`max` semantics.
    SDispatchResult relativeDesk(int delta, bool cycle, bool create, bool populated, int max = 0);
    // Move `window` (selector, empty = focused window) to vdesk `vdeskId`,
    // switching to it if `follow` is set.
    SDispatchResult moveToDesk(int vdeskId, const std::string& window, bool follow);
    // Reset the layout of `desk`, or of every vdesk if `desk` is empty.
    SDispatchResult resetDesk(const std::string& desk);
    // Names set from Lua (hl.plugin.virtual_desktops.set_names). They are
    // merged over the `names` config value and cleared on config reload.
    void setNames(const std::unordered_map<int, std::string>& names);
    // Register a sticky rule given as "window,desk" (e.g. "class:^(kitty)$,3").
    SDispatchResult addStickyRule(const std::string& rule);
}
