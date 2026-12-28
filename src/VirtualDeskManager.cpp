#include "VirtualDeskManager.hpp"
#include "globals.hpp"
#include <hyprland/src/Compositor.hpp>
#include <format>
#include <ranges>
#include <algorithm>
#include <charconv>
#include <hyprland/src/ipc/s2/S2.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <src/desktop/state/GlobalWindowController.hpp>
#include <src/state/MonitorState.hpp>
#include <src/state/WorkspaceState.hpp>
#include <src/state/WorkspacePlacementController.hpp>

VirtualDeskManager::VirtualDeskManager() {
    this->conf = RememberLayoutConf::size;
    getOrCreateVdesk(1);
}

const std::shared_ptr<VirtualDesk>& VirtualDeskManager::activeVdesk() {
    return vdesksMap[m_activeDeskKey];
}

namespace {
    // Marks the plugin as busy moving workspaces around, so the workspace
    // change events it triggers itself are not mistaken for user/app actions.
    struct SApplyingGuard {
        int& counter;
        explicit SApplyingGuard(int& c) : counter(c) {
            ++counter;
        }
        ~SApplyingGuard() {
            --counter;
        }
    };
}

void VirtualDeskManager::changeActiveDesk(std::string& arg, bool apply) {
    int vdeskId = resolveDeskId(arg);
    if (vdeskId < 1) {
        printLog(std::format("invalid vdesk '{}'", arg), Log::WARN);
        return;
    }
    changeActiveDesk(vdeskId, apply);
}

void VirtualDeskManager::changeActiveDesk(int vdeskId, bool apply) {
    if (vdeskId == activeVdesk()->id) {
        cycleWorkspaces();
        return;
    }

    getOrCreateVdesk(vdeskId);
    const int previous = activeVdesk()->id;
    std::erase_if(m_visited, [&](int id) { return id == vdeskId || id == previous; });
    m_visited.insert(m_visited.begin(), previous);
    m_activeDeskKey = vdeskId;
    if (apply)
        applyCurrentVDesk();
    if (onActiveDeskChanged)
        onActiveDeskChanged(vdeskId, previous);
}

void VirtualDeskManager::switchToDesk(int vdeskId) {
    if (vdeskId < 1 || vdeskId == activeVdesk()->id)
        return;
    changeActiveDesk(vdeskId, true);
}

int VirtualDeskManager::lastDeskId(bool populated) {
    for (int id : m_visited) {
        if (!populated || isDeskPopulated(id))
            return id;
    }
    return -1;
}

void VirtualDeskManager::applyCurrentVDesk() {
    auto enabled = currentlyEnabledMonitors();
    if (enabled.empty()) {
        printLog("There are no monitors!");
        return;
    }
    SApplyingGuard guard(m_applying);
    if (isVerbose())
        printLog("applying vdesk " + activeVdesk()->name);
    auto         currentMonitor   = getFocusedMonitor();
    auto         layout           = activeVdesk()->activeLayout(conf);
    PHLWORKSPACE focusedWorkspace = nullptr;
    for (const auto& [desc, workspaceId] : layout) {
        PHLMONITOR mon = findMonitorByDesc(desc);
        if (!mon || !mon->m_enabled) {
            printLog("One of the monitors in the vdesk went bonkers...Will try to find another one");
            mon = VirtualDesk::firstAvailableMonitor(enabled);
            // Big F, we can't do much here
            if (!mon) {
                printLog("There is no enabled monitor at all. I give up :)");
                return;
            }
        }

        auto workspace = State::workspaceState()->query().numbered(Workspace::SWorkspaceNumberedID{workspaceId}).run();
        if (!workspace) {
            printLog("Creating workspace " + std::to_string(workspaceId));
            workspace = State::workspaceState()->createNumbered(Workspace::SWorkspaceNumberedID{workspaceId}, mon);
        }

        if (workspaceMonitor(workspace) != mon)
            State::workspacePlacementController()->moveWorkspaceToMonitor(workspace, mon);

        // Hack: we change the workspace on the current monitor as our last operation,
        // so that we also automatically focus it
        if (currentMonitor && mon->m_id == currentMonitor->m_id) {
            focusedWorkspace = workspace;
            continue;
        }
        mon->changeWorkspace(workspace, false);
    }
    if (currentMonitor && focusedWorkspace)
        currentMonitor->changeWorkspace(focusedWorkspace, false);

    IPC::Socket2::sock()->postEvent(IPC::Socket2::SEvent{VDESKCHANGE_EVENT_STR, std::to_string(m_activeDeskKey)});
}

bool VirtualDeskManager::moveWindowToDesk(int vdeskId, const std::string& windowSelector) {
    if (vdeskId < 1)
        return false;

    PHLWINDOW window = nullptr;
    if (!windowSelector.empty()) {
        window = Desktop::viewState()->query().selector(windowSelector).runWindow();
        if (!window) {
            printLog(std::format("movetodesk: no window matches '{}'", windowSelector), Log::WARN);
            return false;
        }
    } else
        window = Desktop::focusState()->window();
    return moveWindowToDesk(vdeskId, window);
}

bool VirtualDeskManager::moveWindowToDesk(int vdeskId, PHLWINDOW window) {
    if (vdeskId < 1 || !window)
        return false;

    auto vdesk = getOrCreateVdesk(vdeskId);

    const auto& layout = vdesk->activeLayout(conf);
    if (layout.empty()) {
        printLog(std::format("vdesk {} has an empty layout; cannot move window", vdeskId), Log::WARN);
        return false;
    }

    // Prefer the vdesk's workspace on the window's monitor, otherwise take
    // the first workspace of the layout.
    PHLMONITOR monitor = window->m_monitor.lock();
    if (!monitor)
        monitor = Desktop::focusState()->monitor();
    const auto windowDesc = monitorDesc(monitor);
    auto       target     = layout.begin();
    if (!windowDesc.empty() && layout.contains(windowDesc))
        target = layout.find(windowDesc);
    const auto& [targetDesc, wid] = *target;

    PHLWORKSPACE ws = State::workspaceState()->query().numbered(Workspace::SWorkspaceNumberedID{wid}).run();
    if (!ws) {
        auto wsMonitor = findMonitorByDesc(targetDesc);
        if (!wsMonitor)
            wsMonitor = monitor;
        if (!wsMonitor)
            return false;
        ws = State::workspaceState()->createNumbered(Workspace::SWorkspaceNumberedID{wid}, wsMonitor);
    }
    if (!ws)
        return false;

    if (window->m_workspace != ws)
        Desktop::globalWindowController()->moveWindowToWorkspace(window, ws);
    return true;
}

int VirtualDeskManager::getDeskIdFromName(const std::string& name, bool createIfNotFound) {
    int  max_key = -1;
    bool found   = false;
    int  vdesk   = -1;
    for (auto const& [key, val] : vdeskNamesMap) {
        if (val == name) {
            vdesk = key;
            found = true;
            break;
        }
        if (key > max_key)
            max_key = key;
    }
    if (!found && createIfNotFound) {
        for (auto const& [key, _] : vdesksMap)
            max_key = std::max(max_key, key);
        vdesk = std::max(max_key + 1, 1);
        if (vdesk > MAX_VDESK_ID)
            return -1;
        // Remember the name, so the next lookup finds this same vdesk.
        vdeskNamesMap[vdesk] = name;
        getOrCreateVdesk(vdesk);
    }
    return vdesk;
}

int VirtualDeskManager::resolveDeskId(const std::string& desk, bool createIfNotFound) {
    const auto d = trim(desk);
    if (d.empty())
        return -1;
    int id         = 0;
    auto [ptr, ec] = std::from_chars(d.data(), d.data() + d.size(), id);
    if (ptr == d.data() + d.size() && (ec == std::errc{} || ec == std::errc::result_out_of_range))
        return ec == std::errc{} && id >= 1 && id <= MAX_VDESK_ID ? id : -1;
    return getDeskIdFromName(d, createIfNotFound);
}

void VirtualDeskManager::loadLayoutConf() {
    // Having the possibility to change this at any given time
    // poses just too many issues to think about for now.
    // Maybe in a future release :)
    if (confLoaded)
        return;
    conf       = layoutConfFromString(config.rememberLayout->value());
    confLoaded = true;
}

void VirtualDeskManager::cycleWorkspaces() {
    if (!config.cycleWorkspaces->value())
        return;

    SApplyingGuard guard(m_applying);

    // Only the monitors the plugin manages: disabled monitors and HEADLESS-1
    // would otherwise count, and could be picked as the swap partner.
    const auto monitors       = currentlyEnabledMonitors();
    const auto n_monitors     = monitors.size();
    PHLMONITOR currentMonitor = Desktop::focusState()->monitor();
    if (!currentMonitor)
        return;

    // TODO: implement for more than two monitors as well.
    // This probably requires to compute monitors position
    // in order to consistently move left/right or up/down.
    if (n_monitors == 2) {
        if (monitors[0] != currentMonitor && monitors[1] != currentMonitor)
            return;
        auto otherMon = monitors[0] == currentMonitor ? monitors[1] : monitors[0];
        State::workspacePlacementController()->swapActiveWorkspaces(currentMonitor, otherMon);

        auto currentWorkspace = currentMonitor->m_activeWorkspace;
        auto otherWorkspace   = otherMon->m_activeWorkspace;
        activeVdesk()->changeWorkspaceOnMonitor(workspaceNumericID(currentWorkspace), currentMonitor);
        activeVdesk()->changeWorkspaceOnMonitor(workspaceNumericID(otherWorkspace), otherMon);
    } else if (n_monitors > 2) {
        printLog("Cycling workspaces is not yet implemented for more than 2 monitors."
                 "\nIf you would like to have this feature, open an issue on virtual-desktops github repo, or even "
                 "better, open a PR :)");
    }
}

void VirtualDeskManager::deleteInvalidMonitorsOnAllVdesks(const PHLMONITOR& monitor) {
    for (const auto& [_, vdesk] : vdesksMap) {
        // recompute active layout
        vdesk->activeLayout(conf, monitor);
        if (monitor)
            printLog(std::format("Deleting monitor with exclude {}", monitor->m_name));
        vdesk->deleteInvalidMonitorsOnActiveLayout(monitor);
    }
}

void VirtualDeskManager::deleteInvalidMonitorsOnAllVdesks() {
    for (const auto& [_, vdesk] : vdesksMap) {
        // recompute active layout
        vdesk->activeLayout(conf);
        vdesk->deleteInvalidMonitorsOnActiveLayout();
    }
}

void VirtualDeskManager::resetAllVdesks() {
    for (const auto& [_, vdesk] : vdesksMap) {
        vdesk->resetLayout();
    }
}

bool VirtualDeskManager::resetVdesk(const std::string& arg) {
    int vdeskId = resolveDeskId(arg, false);
    if (vdeskId < 1 || !vdesksMap.contains(vdeskId)) {
        printLog("Reset vdesk: " + arg + " not found", Log::WARN);
        return false;
    }

    vdesksMap[vdeskId]->resetLayout();
    return true;
}

bool VirtualDeskManager::isDeskPopulated(int vdeskId) {
    if (!vdesksMap.contains(vdeskId))
        return false;
    auto& vdesk = vdesksMap[vdeskId];
    for (const auto& [_, workspaceId] : vdesk->activeLayout(conf)) {
        auto workspace = State::workspaceState()->query().numbered(Workspace::SWorkspaceNumberedID{workspaceId}).run();
        if (workspace && workspace->getWindowCount() > 0)
            return true;
    }
    return false;
}

int VirtualDeskManager::workspaceOwner(WORKSPACEID workspaceId) {
    // Non-mutating check: deliberately NOT calling activeLayout(conf), since it
    // would rewrite layouts through checkAndAdaptLayout.
    const auto& active = activeVdesk();
    if (active && active->isWorkspaceOnActiveLayout(workspaceId))
        return active->id;

    int owner = -1;
    for (const auto& [id, vdesk] : vdesksMap) {
        if (vdesk && vdesk->isWorkspaceOnActiveLayout(workspaceId) && (owner == -1 || id < owner))
            owner = id;
    }
    return owner;
}

bool VirtualDeskManager::isApplying() const {
    return m_applying > 0;
}

std::vector<int> VirtualDeskManager::getValidDeskIds(bool populatedOnly) {
    const int currentId = activeVdesk()->id;
    std::vector<int> ids;
    ids.reserve(vdesksMap.size());
    for (const auto& [id, _] : vdesksMap) {
        if (id == currentId || !populatedOnly || isDeskPopulated(id))
            ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

int VirtualDeskManager::relativeDeskId(int delta, bool cycle, bool create, bool populated, int max) {
    const int currentId = activeVdesk()->id;
    if (delta == 0)
        return currentId;

    if (create) {
        const long target = std::min(static_cast<long>(currentId) + delta, static_cast<long>(MAX_VDESK_ID));
        if (max > 0) {
            if (currentId > max) {
                // Already out of range: only moving down, or wrapping, gets back into it.
                if (target <= max)
                    return target >= 1 ? target : (cycle ? max : 1);
                return cycle ? 1 : currentId;
            }
            if (cycle)
                return static_cast<int>(((target - 1) % max + max) % max + 1);
            return static_cast<int>(std::clamp(target, 1L, static_cast<long>(max)));
        }
        if (target >= 1)
            return static_cast<int>(target);
        if (!cycle)
            return 1;
        // Wrapping below vdesk 1: continue from the end of the existing vdesks.
    }

    auto ids = getValidDeskIds(populated);
    if (max > 0)
        std::erase_if(ids, [&](int id) { return id > max && id != currentId; });
    auto it  = std::find(ids.begin(), ids.end(), currentId);
    if (it == ids.end())
        return currentId;

    const long n      = static_cast<long>(ids.size());
    long       target = (it - ids.begin()) + delta;
    if (cycle)
        target = ((target % n) + n) % n;
    else
        target = std::clamp(target, 0L, n - 1);
    return ids[target];
}

std::optional<SVdeskInfo> VirtualDeskManager::deskInfo(int vdeskId) {
    if (!vdesksMap.contains(vdeskId)) {
        if (!vdeskNamesMap.contains(vdeskId))
            return std::nullopt;
        // Configured in `names`, but never visited yet.
        return SVdeskInfo{.id = vdeskId, .name = vdeskNamesMap[vdeskId], .active = false, .windows = 0, .workspaces = {}};
    }

    auto&      desk = vdesksMap[vdeskId];
    SVdeskInfo info{.id = vdeskId, .name = desk->name, .active = activeVdesk().get() == desk.get(), .windows = 0, .workspaces = {}};
    for (auto const& [_, workspaceId] : desk->activeLayout(conf)) {
        auto workspace = State::workspaceState()->query().numbered(Workspace::SWorkspaceNumberedID{workspaceId}).run();
        if (workspace)
            info.windows += workspace->getWindowCount();
        info.workspaces.push_back(workspaceId);
    }
    std::sort(info.workspaces.begin(), info.workspaces.end());
    return info;
}

std::vector<SVdeskInfo> VirtualDeskManager::deskInfos() {
    std::vector<int> ids;
    for (const auto& [id, _] : vdesksMap)
        ids.push_back(id);
    for (const auto& [id, _] : vdeskNamesMap) {
        if (!vdesksMap.contains(id))
            ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());

    std::vector<SVdeskInfo> infos;
    for (int id : ids) {
        if (auto info = deskInfo(id))
            infos.push_back(*info);
    }
    return infos;
}

std::vector<SLayoutEntry> VirtualDeskManager::layoutInfo(int vdeskId) {
    std::vector<SLayoutEntry> entries;
    if (!vdesksMap.contains(vdeskId))
        return entries;
    for (const auto& [desc, workspaceId] : vdesksMap[vdeskId]->activeLayout(conf)) {
        auto mon = findMonitorByDesc(desc);
        entries.push_back(SLayoutEntry{.monitor = mon ? mon->m_name : desc, .description = desc, .monitorId = mon ? (int64_t)mon->m_id : -1, .workspace = workspaceId});
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.workspace < b.workspace; });
    return entries;
}

std::shared_ptr<VirtualDesk> VirtualDeskManager::getOrCreateVdesk(int vdeskId) {
    if (!vdeskNamesMap.contains(vdeskId))
        vdeskNamesMap[vdeskId] = std::to_string(vdeskId);
    if (!vdesksMap.contains(vdeskId)) {
        if (isVerbose())
            printLog("creating new vdesk with id " + std::to_string(vdeskId));
        auto vdesk = vdesksMap[vdeskId] = std::make_shared<VirtualDesk>(vdeskId, vdeskNamesMap[vdeskId]);
        return vdesk;
    }
    return vdesksMap[vdeskId];
}

void VirtualDeskManager::invalidateAllLayouts() {
    for (const auto& [_, vdesk] : vdesksMap) {
        vdesk->invalidateActiveLayout();
    }
}

PHLMONITOR VirtualDeskManager::getFocusedMonitor() {
    PHLMONITOR currentMonitor = Desktop::focusState()->monitor();
    // This can happen when we receive the "on disconnect" signal
    // let's just take first monitor we can find
    if (currentMonitor && (!currentMonitor->m_enabled || !currentMonitor->m_output)) {
        for (auto mon : State::monitorState()->monitors()) {
            if (mon->m_enabled && mon->m_output)
                return mon;
        }
        return nullptr;
    }
    return currentMonitor;
}
