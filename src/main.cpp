#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/helpers/Color.hpp>
#include <hyprland/src/helpers/MiscFunctions.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/ipc/s1/S1.hpp>
#include <hyprland/src/ipc/s2/S2.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>

#include "globals.hpp"
#include "VirtualDeskManager.hpp"
#include "utils.hpp"
#include "sticky_apps.hpp"
#include "lua_bindings.hpp"
#include "actions.hpp"

#include <plugins/PluginAPI.hpp>
#include <src/desktop/DesktopTypes.hpp>
#include <src/desktop/state/WindowState.hpp>
#include <src/desktop/state/GlobalWindowController.hpp>
#include <src/desktop/state/FocusState.hpp>
#include <charconv>
#include <chrono>
#include <ranges>
#include <unordered_set>
#include <vector>

using namespace Hyprutils::Memory;

static CHyprSignalListener           onWorkspaceChangeHook   = nullptr;
static CHyprSignalListener           onWindowOpenHook        = nullptr;
static CHyprSignalListener           onConfigReloadedHook    = nullptr;
static CHyprSignalListener           onConfigPreReloadHook   = nullptr;
static CHyprSignalListener           onPreMonitorAddedHook   = nullptr;
static CHyprSignalListener           onMonitorAddedHook      = nullptr;
static CHyprSignalListener           onPreMonitorRemovedHook = nullptr;
static CHyprSignalListener           onMonitorRemovedHook    = nullptr;

std::unique_ptr<VirtualDeskManager>  manager = std::make_unique<VirtualDeskManager>();
std::vector<StickyApps::SStickyRule> stickyRules;
bool                                 notifiedInit          = false;
bool                                 monitorLayoutChanging = false;
// Names set with the Lua `set_names` function; applied over `names`.
static std::unordered_map<int, std::string> luaNames;
// The names applied from `names` and `set_names` last time, so names removed
// from the config can be dropped. Names given on the fly (`vdesk("coding")`)
// are not in here and stay.
static std::unordered_map<int, std::string> configuredNames;

// `names` is "id:name, id:name, ...".
void parseNamesConf(const std::string& conf) {
    std::unordered_map<int, std::string> names;
    bool                                 malformed = false;
    if (conf != "unset") {
        for (const auto part : std::views::split(conf, ',')) {
            const auto rule = trim(std::string{part.begin(), part.end()});
            if (rule.empty())
                continue;
            const auto delim = rule.find(':');
            const auto idStr = trim(rule.substr(0, delim));
            const auto name  = delim == std::string::npos ? "" : trim(rule.substr(delim + 1));
            int        id    = 0;
            auto [ptr, ec]   = std::from_chars(idStr.data(), idStr.data() + idStr.size(), id);
            if (ec != std::errc{} || ptr != idStr.data() + idStr.size() || id < 1 || id > MAX_VDESK_ID || name.empty() || isNumeric(name)) {
                malformed = true;
                continue;
            }
            names[id] = name;
        }
    }
    for (const auto& [vdeskId, name] : luaNames)
        names[vdeskId] = name;

    for (const auto& [vdeskId, _] : configuredNames) {
        if (names.contains(vdeskId))
            continue;
        if (manager->vdesksMap.contains(vdeskId))
            manager->vdeskNamesMap[vdeskId] = std::to_string(vdeskId);
        else
            manager->vdeskNamesMap.erase(vdeskId);
    }
    for (const auto& [vdeskId, name] : names)
        manager->vdeskNamesMap[vdeskId] = name;
    configuredNames = std::move(names);

    for (auto const& [i, vdesk] : manager->vdesksMap)
        vdesk->name = manager->vdeskNamesMap[i];

    if (malformed) {
        printLog(std::format("malformed names config '{}', expected \"id:name, id:name, ...\"", conf), Log::ERR);
        // #aa1245
        HyprlandAPI::addNotification(PHANDLE, "Syntax error in your virtual-desktops names config", CHyprColor{4289335877}, 8000);
    }
}

static SDispatchResult fail(std::string error) {
    printLog(error, Log::WARN);
    return SDispatchResult{.success = false, .error = std::move(error)};
}

SDispatchResult Actions::switchDesk(const std::string& desk) {
    const int vdeskId = manager->resolveDeskId(desk);
    if (vdeskId < 1)
        return fail(std::format("invalid vdesk '{}'", desk));
    manager->changeActiveDesk(vdeskId, true);
    return {};
}

SDispatchResult Actions::lastDesk(bool populated) {
    const int vdeskId = manager->lastDeskId(populated);
    if (vdeskId < 1)
        return fail(populated ? "there is no last visited vdesk with windows" : "there is no last visited vdesk");
    manager->switchToDesk(vdeskId);
    return {};
}

SDispatchResult Actions::relativeDesk(int delta, bool cycle, bool create, bool populated, int max) {
    manager->switchToDesk(manager->relativeDeskId(delta, cycle, create, populated, max));
    return {};
}

SDispatchResult Actions::moveToDesk(int vdeskId, const std::string& window, bool follow) {
    if (vdeskId < 1)
        return fail("target vdesk not found");
    if (!manager->moveWindowToDesk(vdeskId, window))
        return fail(window.empty() ? "no focused window to move" : std::format("no window matches '{}'", window));
    if (follow)
        manager->switchToDesk(vdeskId);
    return {};
}

SDispatchResult Actions::resetDesk(const std::string& desk) {
    if (trim(desk).empty()) {
        printLog("Resetting all vdesks to default layouts");
        manager->resetAllVdesks();
    } else {
        printLog("Resetting vdesk " + desk);
        if (!manager->resetVdesk(desk))
            return fail(std::format("vdesk '{}' not found", desk));
    }
    manager->applyCurrentVDesk();
    StickyApps::matchRules(stickyRules, manager);
    return {};
}

void Actions::setNames(const std::unordered_map<int, std::string>& names) {
    for (const auto& [vdeskId, name] : names)
        luaNames[vdeskId] = name;
    parseNamesConf(config.names->value());
}

SDispatchResult Actions::addStickyRule(const std::string& value) {
    StickyApps::SStickyRule rule;
    if (!StickyApps::parseRule(value, rule, manager))
        return fail(std::format("invalid sticky rule '{}' (expected \"window,desk\", e.g. \"class:^(kitty)$,3\")", value));
    stickyRules.push_back(rule);
    return {};
}

std::string printVDeskDispatch(IPC::Socket1::eOutputFormat format, std::string arg) {
    arg.erase(0, PRINTDESK_DISPATCH_STR.length());
    printLog(std::format("Got {}", arg));

    int         vdeskId;
    std::string vdeskName;
    arg = trim(arg);
    if (!arg.empty()) {
        vdeskId = manager->resolveDeskId(arg, false);
        if (vdeskId > 0 && manager->vdeskNamesMap.contains(vdeskId))
            vdeskName = manager->vdeskNamesMap[vdeskId];
        else
            vdeskName = "not found";
    } else {
        vdeskId   = manager->activeVdesk()->id;
        vdeskName = manager->activeVdesk()->name;
    }

    if (format == IPC::Socket1::FORMAT_NORMAL) {
        return std::format("Virtual desk {}: {}", vdeskId, vdeskName);

    } else if (format == IPC::Socket1::FORMAT_JSON) {
        return std::format(R"#({{
    "virtualdesk": {{
        "id": {},
        "name": "{}"
    }}
}})#",
                           vdeskId, escapeJSONStrings(vdeskName));
    }
    return "";
}

std::string printStateDispatch(IPC::Socket1::eOutputFormat format, std::string arg) {
    const auto  infos = manager->deskInfos();
    std::string out;

    auto        joinWorkspaces = [](const SVdeskInfo& info) {
        std::string workspaces;
        for (size_t i = 0; i < info.workspaces.size(); i++)
            workspaces += std::format("{}{}", i ? ", " : "", info.workspaces[i]);
        return workspaces;
    };

    if (format == IPC::Socket1::FORMAT_NORMAL) {
        out += "Virtual desks\n";
        for (const auto& info : infos)
            out += std::format("- {}: {}\n  Focused: {}\n  Populated: {}\n  Workspaces: {}\n  Windows: {}\n\n", info.name, info.id, info.active, info.windows > 0,
                               joinWorkspaces(info), info.windows);
        // remove last newline
        if (!infos.empty())
            out.pop_back();
    } else if (format == IPC::Socket1::FORMAT_JSON) {
        std::string vdesks;
        for (size_t i = 0; i < infos.size(); i++) {
            const auto& info = infos[i];
            vdesks += std::format(
                R"#({}{{
    "id": {},
    "name": "{}",
    "focused": {},
    "populated": {},
    "workspaces": [{}],
    "windows": {}
}})#",
                i ? "," : "", info.id, escapeJSONStrings(info.name), info.active, info.windows > 0, joinWorkspaces(info), info.windows);
        }
        out += std::format(R"#([{}])#", vdesks);
    }
    return out;
}

std::string printLayoutDispatch(IPC::Socket1::eOutputFormat format, std::string arg) {
    auto        activeDesk = manager->activeVdesk();
    auto        layout     = manager->layoutInfo(activeDesk->id);
    std::string out;
    if (format == IPC::Socket1::FORMAT_NORMAL) {
        out += std::format("Active desk: {}\nActive layout size: {};\nMonitors:", activeDesk->name, layout.size());
        for (const auto& entry : layout)
            out += std::format("\n\t{}; Workspace {}", entry.monitor, entry.workspace);
    } else if (format == IPC::Socket1::FORMAT_JSON) {
        out += std::format(R"#({{
            "activeDesk": "{}",
            "activeLayoutSize": {},
            "monitors": [
                )#",
                           escapeJSONStrings(activeDesk->name), layout.size());
        for (size_t i = 0; i < layout.size(); i++) {
            out += std::format(R"#({}{{
                "monitorId": {},
                "workspace": {}
            }})#",
                               i ? "," : "", layout[i].monitorId, layout[i].workspace);
        }
        out += "]\n}";
    }
    return out;
}

// Hyprland can bring a workspace that belongs to another vdesk onto a monitor
// by itself: an app asking for focus/activation (e.g. relaunching Steam while
// it already runs on another vdesk), a `workspace` dispatch, a window rule...
// The active vdesk would then show a mix of its own and foreign workspaces,
// and any later layout update (e.g. cycleworkspaces) would record the foreign
// workspace in the active vdesk too: the same workspace then "floats" between
// vdesks while the replaced one becomes unreachable until `vdeskreset`.
// Instead, follow the workspace and switch to the vdesk that owns it. This runs
// deferred, once Hyprland finished its own focus/workspace change.
static UP<SEventLoopDoLaterLock> pendingFollow;

// A window that a `follow = false` sticky rule just moved to another vdesk.
// Hyprland focuses new windows, which would pull its (hidden) workspace on
// screen and make us follow it. Within a short time after the move, undo that
// instead. Later focus changes (the user focusing the window) follow normally.
static PHLWINDOWREF                          quietWindow;
static std::chrono::steady_clock::time_point quietUntil;

static bool isQuietFocus(WORKSPACEID workspaceId) {
    auto window = quietWindow.lock();
    if (!window || std::chrono::steady_clock::now() > quietUntil)
        return false;
    return window->m_workspace && workspaceNumericID(window->m_workspace) == workspaceId;
}

static void followForeignWorkspace(WORKSPACEID workspaceId) {
    if (monitorLayoutChanging || manager->isApplying())
        return;

    auto workspace = State::workspaceState()->query().numbered(Workspace::SWorkspaceNumberedID{workspaceId}).run();
    auto monitor   = workspaceMonitor(workspace);
    // Still on screen? Otherwise something else changed it back meanwhile.
    if (!monitor || !monitor->m_enabled || monitor->m_activeWorkspace != workspace)
        return;

    const int owner = manager->workspaceOwner(workspaceId);
    if (owner < 1 || owner == manager->activeVdesk()->id)
        return;

    if (isQuietFocus(workspaceId)) {
        quietWindow.reset();
        // Put the active vdesk's workspaces back on screen.
        manager->applyCurrentVDesk();
        return;
    }

    if (isVerbose())
        printLog(std::format("workspace {} of vdesk {} was focused, following it", workspaceId, owner));
    manager->switchToDesk(owner);
}

void onWorkspaceChange(PHLWORKSPACE workspace) {
    // Workspace changes the plugin makes itself are already recorded.
    if (monitorLayoutChanging || manager->isApplying())
        return;

    auto monitor = workspaceMonitor(workspace);
    if (!monitor || !monitor->m_enabled)
        return;

    auto vdesk = manager->activeVdesk();

    // A workspace belongs to a single vdesk. A workspace owned by another
    // vdesk must not be recorded in the active vdesk's layout: otherwise the
    // same workspace ends up in two layouts, and its windows follow along on
    // every vdesk switch. Switch to its vdesk instead (see
    // followForeignWorkspace). Our own and not-yet-owned workspaces keep
    // updating the active layout.
    WORKSPACEID workspaceId = workspaceNumericID(workspace);
    if (workspaceId == INVALID_WORKSPACEID)
        return;

    const int owner = manager->workspaceOwner(workspaceId);
    if (owner > 0 && owner != vdesk->id) {
        pendingFollow = g_pEventLoopManager->doLaterLock([workspaceId] { followForeignWorkspace(workspaceId); });
        return;
    }

    vdesk->changeWorkspaceOnMonitor(workspaceId, monitor);
    if (isVerbose()) {
        printLog("workspace changed on vdesk " + std::to_string(vdesk->id) + ": workspace id " + std::to_string(workspaceId) + "; on monitor " + std::to_string(monitor->m_id));
    }
}

void onWindowOpen(PHLWINDOW window) {
    const auto* rule = StickyApps::matchRuleOnWindow(stickyRules, manager, window);
    if (!rule)
        return;
    if (rule->follow) {
        manager->switchToDesk(rule->vdesk);
        return;
    }
    quietWindow = window;
    quietUntil  = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
}

// After a monitor removal the vdesk layouts are recomputed for the new
// monitor set. Workspaces that lived on the removed monitors can end up
// referenced by no vdesk layout at all; their windows would then be
// unreachable through the vdesk bindings until the monitors are reattached.
// Merge those windows into the active vdesk's layout so nothing is lost.
static void rehomeWindowsOnUnownedWorkspaces() {
    if (currentlyEnabledMonitors().empty())
        return;

    std::unordered_set<WORKSPACEID> owned;
    for (const auto& [_, vdesk] : manager->vdesksMap) {
        for (const auto& [__, workspaceId] : vdesk->activeLayout(manager->conf))
            owned.insert(workspaceId);
    }

    auto active = manager->activeVdesk();
    auto layout = active->activeLayout(manager->conf);
    if (layout.empty())
        return;

    // Prefer the workspace of the focused monitor so the rescued windows
    // show up where the user is looking; fall back to the first layout entry.
    WORKSPACEID targetId = layout.begin()->second;
    auto focusedMonitor  = Desktop::focusState()->monitor();
    if (focusedMonitor) {
        auto desc = monitorDesc(focusedMonitor);
        if (layout.contains(desc))
            targetId = layout.at(desc);
    }
    auto targetWorkspace = State::workspaceState()->query().numbered(Workspace::SWorkspaceNumberedID{targetId}).run();
    if (!targetWorkspace)
        return;

    for (const auto& window : Desktop::windowState()->windows()) {
        auto workspace = window->m_workspace;
        if (!workspace)
            continue;
        // Named and special workspaces are not managed by the plugin.
        auto workspaceId = workspaceNumericID(workspace);
        if (workspaceId == INVALID_WORKSPACEID)
            continue;
        if (owned.contains(workspaceId))
            continue;
        if (workspace == targetWorkspace)
            continue;
        if (isVerbose())
            printLog(std::format("re-homing window from unowned workspace {} to workspace {}", workspaceId, targetId));
        Desktop::globalWindowController()->moveWindowToWorkspace(window, targetWorkspace);
    }
}

void onPreMonitorRemoved(PHLMONITOR monitor) {
    if (monitor->m_name == std::string("HEADLESS-1")) {
        return;
    }
    if (isVerbose())
        printLog("Monitor PRE disconnect called with disabled monitor " + monitor->m_name);
    monitorLayoutChanging = true;
}

void onMonitorRemoved(PHLMONITOR monitor) {
    if (monitor->m_name == std::string("HEADLESS-1")) {
        return;
    }
    if (isVerbose())
        printLog("Monitor disconnect called with disabled monitor " + monitor->m_name);

    monitorLayoutChanging = false;
    if (!currentlyEnabledMonitors(monitor).empty()) {
        manager->invalidateAllLayouts();
        manager->deleteInvalidMonitorsOnAllVdesks(monitor);
        rehomeWindowsOnUnownedWorkspaces();
        manager->applyCurrentVDesk();
        StickyApps::matchRules(stickyRules, manager);
    }
}

void onPreMonitorAdded(PHLMONITOR monitor) {
    if (monitor->m_name == std::string("HEADLESS-1")) {
        return;
    }
    if (isVerbose())
        printLog("Monitor PRE connect called with monitor " + monitor->m_name);
    monitorLayoutChanging = true;
}

void onMonitorAdded(PHLMONITOR monitor) {
    if (monitor->m_name == std::string("HEADLESS-1")) {
        return;
    }
    if (isVerbose())
        printLog("Monitor connect called with monitor " + monitor->m_name);
    monitorLayoutChanging = false;
    manager->invalidateAllLayouts();
    manager->deleteInvalidMonitorsOnAllVdesks();
    manager->applyCurrentVDesk();
    StickyApps::matchRules(stickyRules, manager);
}

// Sticky rules are re-registered by the config on every reload: drop the old
// ones first, so rules don't pile up and removed rules stop applying.
// (Only the Lua config manager emits preReload.)
void onConfigPreReload() {
    stickyRules.clear();
    luaNames.clear();
}

void onConfigReloaded() {
    if (config.notifyInit->value() && !notifiedInit) {
        HyprlandAPI::addNotification(PHANDLE, "Virtual desk Initialized successfully!", CHyprColor{0.f, 1.f, 1.f, 1.f}, 5000);
        notifiedInit = true;
    }
    parseNamesConf(config.names->value());
    manager->loadLayoutConf();
    reannounceLuaEvents();
}

static void registerCommand(const std::string& name, bool exact, std::string (*fn)(IPC::Socket1::eOutputFormat, std::string)) {
    IPC::Socket1::SCommand cmd;
    cmd.name = name;
    cmd.match = exact ? IPC::Socket1::COMMAND_MATCH_EXACT : IPC::Socket1::COMMAND_MATCH_PREFIX;
    cmd.handler = [fn](const IPC::Socket1::SRequest& request) {
        return IPC::Socket1::SResponse{fn(request.format, request.command)};
    };
    auto ptr = HyprlandAPI::registerHyprCtlCommand(PHANDLE, cmd);
    if (!ptr)
        printLog(std::format("Failed to register hyprctl command: {}", name));
}

void registerHyprctlCommands() {
    registerCommand(PRINTLAYOUT_DISPATCH_STR, true, printLayoutDispatch);
    registerCommand(PRINTSTATE_DISPATCH_STR, true, printStateDispatch);
    registerCommand(PRINTDESK_DISPATCH_STR, false, printVDeskDispatch);
}

// Do NOT change this function.
APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;

    const std::string COMPOSITOR_HASH = __hyprland_api_get_hash();
    const std::string CLIENT_HASH     = __hyprland_api_get_client_hash();

    // ALWAYS add this to your plugins. It will prevent random crashes coming from
    // mismatched header versions.
    if (COMPOSITOR_HASH != CLIENT_HASH) {
        HyprlandAPI::addNotification(PHANDLE, "[virtual-desktops] Mismatched headers! Can't proceed.", CHyprColor{1.0, 0.2, 0.2, 1.0}, 5000);
        throw std::runtime_error("[virtual-desktops] Version mismatch");
    }

    // Configs
    HyprlandAPI::addConfigValueV2(PHANDLE, config.names);
    HyprlandAPI::addConfigValueV2(PHANDLE, config.cycleWorkspaces);
    HyprlandAPI::addConfigValueV2(PHANDLE, config.cyclePopulatedOnly);
    HyprlandAPI::addConfigValueV2(PHANDLE, config.rememberLayout);
    HyprlandAPI::addConfigValueV2(PHANDLE, config.notifyInit);
    HyprlandAPI::addConfigValueV2(PHANDLE, config.verboseLogging);
    HyprlandAPI::addConfigValueV2(PHANDLE, config.monitorOrder);

    onWorkspaceChangeHook   = Event::bus()->m_events.workspace.active.listen(onWorkspaceChange);
    onWindowOpenHook        = Event::bus()->m_events.window.open.listen(onWindowOpen);
    onConfigReloadedHook    = Event::bus()->m_events.config.reloaded.listen(onConfigReloaded);
    onConfigPreReloadHook   = Event::bus()->m_events.config.preReload.listen(onConfigPreReload);
    onPreMonitorAddedHook   = Event::bus()->m_events.monitor.preAdded.listen(onPreMonitorAdded);
    onPreMonitorRemovedHook = Event::bus()->m_events.monitor.preRemoved.listen(onPreMonitorRemoved);
    onMonitorAddedHook      = Event::bus()->m_events.monitor.added.listen(onMonitorAdded);
    onMonitorRemovedHook    = Event::bus()->m_events.monitor.removed.listen(onMonitorRemoved);

    registerHyprctlCommands();
    registerLuaBindings(PHANDLE);
    manager->onActiveDeskChanged = [](int id, int previous) { emitVdeskChanged(id, manager->activeVdesk()->name, previous); };

    // Initialize first vdesk
    HyprlandAPI::reloadConfig();
    return {"virtual-desktops", "Virtual desktop like workspaces", "LevMyskin", PLUGIN_VERSION.string};
}

APICALL EXPORT void PLUGIN_EXIT() {
    // Plugin events are not removed automatically; a later load would fail to
    // register them again.
    manager->onActiveDeskChanged = nullptr;
    pendingFollow.reset();
    quietWindow.reset();
    unregisterLuaBindings(PHANDLE);
}
