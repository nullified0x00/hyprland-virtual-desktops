#pragma once

#ifndef VDESK_MANAGER_H
#define VDESK_MANAGER_H

#include "VirtualDesk.hpp"
#include <functional>
#include <optional>

// Snapshot of a vdesk, shared by `hyprctl printstate` and the Lua query API.
struct SVdeskInfo {
    int                      id;
    std::string              name;
    bool                     active;
    unsigned int             windows;
    std::vector<WORKSPACEID> workspaces;
};

// One monitor -> workspace entry of a vdesk layout.
struct SLayoutEntry {
    std::string monitor;     // connector name (e.g. DP-1), or the stored key if the monitor is not connected
    std::string description; // stable key the layout is stored under
    int64_t     monitorId;   // -1 if the monitor is not connected
    WORKSPACEID workspace;
};

class VirtualDeskManager {

  public:
    VirtualDeskManager();
    std::unordered_map<int, std::shared_ptr<VirtualDesk>> vdesksMap;
    std::unordered_map<int, std::string>                  vdeskNamesMap = {{1, "1"}};
    RememberLayoutConf                                    conf;
    // Called after the active vdesk changed (and was applied): (new id, previous id).
    std::function<void(int, int)>                         onActiveDeskChanged;
    const std::shared_ptr<VirtualDesk>&                   activeVdesk();
    void                                                  changeActiveDesk(std::string&, bool);
    void                                                  changeActiveDesk(int, bool);
    // Like changeActiveDesk(id, true), but does nothing (in particular, does
    // not cycle workspaces) when `id` is already the active vdesk.
    void                                                  switchToDesk(int vdeskId);
    void                                                  applyCurrentVDesk();
    // Moves `window` (a Hyprland window selector, empty = focused window) to
    // vdesk `vdeskId`. Returns false if there is no window to move.
    bool                                                  moveWindowToDesk(int vdeskId, const std::string& window);
    bool                                                  moveWindowToDesk(int vdeskId, PHLWINDOW window);
    void                                                  loadLayoutConf();
    void                                                  invalidateAllLayouts();
    void                                                  resetAllVdesks();
    bool                                                  resetVdesk(const std::string& arg);
    void                                                  deleteInvalidMonitorsOnAllVdesks(const PHLMONITOR&);
    void                                                  deleteInvalidMonitorsOnAllVdesks();
    // Target of a relative move by `delta` vdesks from the active one.
    // create == false: walks the existing vdesks (sorted by id, honoring
    //   cycle_populated_only), clamping at the ends unless `cycle` is set.
    // create == true: walks vdesk ids numerically (missing vdesks get created
    //   on switch). Below vdesk 1 it wraps to the existing vdesks if `cycle`
    //   is set, otherwise it stops at vdesk 1.
    // max > 0: vdesks above `max` are out of range. With `create`, ids wrap
    //   within 1..max if `cycle` is set, otherwise they stop at `max`; without
    //   `create`, existing vdesks above `max` are skipped. If the active vdesk
    //   is already above `max`, moving up stays put (or wraps to vdesk 1).
    // populated: skip existing vdesks that have no windows (the active one
    //   stays reachable). With `create`, only used when wrapping below vdesk 1.
    int                                                   relativeDeskId(int delta, bool cycle, bool create, bool populated, int max = 0);
    // The most recently visited vdesk other than the active one, or -1. With
    // `populated`, the most recent one that has windows.
    int                                                   lastDeskId(bool populated = false);
    int                                                   getDeskIdFromName(const std::string& name, bool createIfNotFound = true);
    // Resolves a vdesk given by id or name. Returns -1 if it cannot be
    // resolved (and `createIfNotFound` is false, for names).
    int                                                   resolveDeskId(const std::string& desk, bool createIfNotFound = true);
    bool                                                  isDeskPopulated(int vdeskId);
    // The vdesk whose active layout holds `workspaceId` (the active vdesk
    // wins ties), or -1 if no vdesk owns it.
    int                                                   workspaceOwner(WORKSPACEID workspaceId);
    // True while the plugin itself is switching workspaces around.
    bool                                                  isApplying() const;

    std::optional<SVdeskInfo>                             deskInfo(int vdeskId);
    // Every known vdesk (visited or configured in `names`), sorted by id.
    std::vector<SVdeskInfo>                               deskInfos();
    std::vector<SLayoutEntry>                             layoutInfo(int vdeskId);

  private:
    int                               m_activeDeskKey = 1;
    bool                              confLoaded      = false;
    int                               m_applying      = 0;
    void                              cycleWorkspaces();
    std::shared_ptr<VirtualDesk>      getOrCreateVdesk(int vdeskId);
    // Visited vdesks, most recent first, never containing the active one.
    std::vector<int>                  m_visited;
    std::vector<int>                  getValidDeskIds(bool populated);
    PHLMONITOR                        getFocusedMonitor();
};

extern std::unique_ptr<VirtualDeskManager> manager;
#endif
