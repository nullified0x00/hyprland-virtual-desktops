#include "lua_bindings.hpp"
#include "actions.hpp"
#include "VirtualDeskManager.hpp"
#include "utils.hpp"
#include "sticky_apps.hpp"

#include <hyprland/src/event/EventBus.hpp>

#include <plugins/PluginAPI.hpp>
#include <src/desktop/state/FocusState.hpp>
#include <src/desktop/state/WindowState.hpp>
#include <src/desktop/view/window/Window.hpp>
#include <optional>
#include <stdexcept>

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

// hl.plugin.virtual_desktops.*
//
// Actions return `true`, or `false, error` when nothing could be done (e.g. no
// window to move) or an argument is malformed. Like Hyprland's own Lua API,
// errors are reported (logged) instead of raised, so a typo cannot abort the
// rest of the config.

namespace {
    const char* const NAMESPACE      = "virtual_desktops";
    const char* const CHANGED_EVENT  = "virtual_desktops.vdesk_changed";

    SP<Event::CEventBus::CCustomEvent> vdeskChangedEvent;

    // ---- argument helpers -------------------------------------------------

    // Thrown by the argument helpers; turned into `false, message` by
    // `guarded`. (luaL_error would longjmp over live C++ objects.)
    struct SArgError : std::runtime_error {
        using std::runtime_error::runtime_error;
    };

    // Index of the options table at `idx`, or 0 if absent/nil.
    int optTable(lua_State* L, int idx) {
        if (lua_isnoneornil(L, idx))
            return 0;
        if (!lua_istable(L, idx))
            throw SArgError(std::format("bad argument #{} (table expected, got {})", idx, luaL_typename(L, idx)));
        return lua_absindex(L, idx);
    }

    [[noreturn]] void fieldError(lua_State* L, const char* field, const char* expected) {
        const std::string got = luaL_typename(L, -1);
        lua_pop(L, 1);
        throw SArgError(std::format("bad option '{}' ({} expected, got {})", field, expected, got));
    }

    bool optBoolField(lua_State* L, int table, const char* field, bool def) {
        if (!table)
            return def;
        lua_getfield(L, table, field);
        bool value = def;
        if (lua_isboolean(L, -1))
            value = lua_toboolean(L, -1);
        else if (!lua_isnil(L, -1))
            fieldError(L, field, "boolean");
        lua_pop(L, 1);
        return value;
    }

    int optIntField(lua_State* L, int table, const char* field, int def, int min, int max) {
        if (!table)
            return def;
        lua_getfield(L, table, field);
        int value = def;
        if (lua_isinteger(L, -1)) {
            const auto v = lua_tointeger(L, -1);
            lua_pop(L, 1);
            if (v < min || v > max)
                throw SArgError(std::format("bad option '{}' (must be between {} and {})", field, min, max));
            return static_cast<int>(v);
        } else if (!lua_isnil(L, -1))
            fieldError(L, field, "integer");
        lua_pop(L, 1);
        return value;
    }

    int optStepField(lua_State* L, int table) {
        return optIntField(L, table, "step", 1, 1, 1000);
    }

    // `max` option of the relative vdesk functions, 0 when not given (no limit).
    int optMaxField(lua_State* L, int table) {
        return optIntField(L, table, "max", 0, 1, MAX_VDESK_ID);
    }

    std::string optStringField(lua_State* L, int table, const char* field) {
        if (!table)
            return "";
        lua_getfield(L, table, field);
        std::string value;
        if (lua_type(L, -1) == LUA_TSTRING)
            value = lua_tostring(L, -1);
        else if (!lua_isnil(L, -1))
            fieldError(L, field, "string");
        lua_pop(L, 1);
        return value;
    }

    // A vdesk given by id (integer) or name (string).
    std::string checkDesk(lua_State* L, int idx) {
        if (lua_isinteger(L, idx))
            return std::to_string(lua_tointeger(L, idx));
        if (lua_type(L, idx) == LUA_TSTRING)
            return lua_tostring(L, idx);
        throw SArgError(std::format("bad argument #{} (vdesk id or name expected, got {})", idx, luaL_typename(L, idx)));
    }

    std::optional<std::string> optDesk(lua_State* L, int idx) {
        if (lua_isnoneornil(L, idx))
            return std::nullopt;
        return checkDesk(L, idx);
    }

    int pushResult(lua_State* L, const SDispatchResult& result) {
        lua_pushboolean(L, result.success);
        if (!result.success) {
            lua_pushstring(L, result.error.c_str());
            return 2;
        }
        return 1;
    }

    template <int (*FN)(lua_State*)>
    int guarded(lua_State* L) {
        try {
            return FN(L);
        } catch (const SArgError& e) {
            printLog(std::format("hl.plugin.{}: {}", NAMESPACE, e.what()), Log::ERR);
            lua_pushboolean(L, false);
            lua_pushstring(L, e.what());
        } catch (const std::exception& e) {
            // Nothing may unwind through Lua's C frames: that would take
            // Hyprland down.
            printLog(std::format("hl.plugin.{}: internal error: {}", NAMESPACE, e.what()), Log::ERR);
            lua_pushboolean(L, false);
            lua_pushstring(L, std::format("internal error: {}", e.what()).c_str());
        } catch (...) {
            printLog(std::format("hl.plugin.{}: unknown internal error", NAMESPACE), Log::ERR);
            lua_pushboolean(L, false);
            lua_pushstring(L, "internal error");
        }
        return 2;
    }

    // ---- result helpers ---------------------------------------------------

    void setField(lua_State* L, const char* key, const std::string& value) {
        lua_pushlstring(L, value.data(), value.size());
        lua_setfield(L, -2, key);
    }

    void setField(lua_State* L, const char* key, lua_Integer value) {
        lua_pushinteger(L, value);
        lua_setfield(L, -2, key);
    }

    void setBoolField(lua_State* L, const char* key, bool value) {
        lua_pushboolean(L, value);
        lua_setfield(L, -2, key);
    }

    void pushDesk(lua_State* L, const SVdeskInfo& info) {
        lua_createtable(L, 0, 6);
        setField(L, "id", info.id);
        setField(L, "name", info.name);
        setBoolField(L, "active", info.active);
        setBoolField(L, "populated", info.windows > 0);
        setField(L, "windows", (lua_Integer)info.windows);
        lua_createtable(L, info.workspaces.size(), 0);
        for (size_t i = 0; i < info.workspaces.size(); i++) {
            lua_pushinteger(L, info.workspaces[i]);
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "workspaces");
    }

    // ---- actions ----------------------------------------------------------

    // vdesk(desk)
    int luaVdesk(lua_State* L) {
        return pushResult(L, Actions::switchDesk(checkDesk(L, 1)));
    }

    // `populated` option of the relative vdesk functions, defaulting to `cycle_populated_only`.
    bool optPopulatedField(lua_State* L, int table) {
        return optBoolField(L, table, "populated", config.cyclePopulatedOnly->value());
    }

    // lastdesk({ populated })
    int luaLastDesk(lua_State* L) {
        const int opts = optTable(L, 1);
        return pushResult(L, Actions::lastDesk(optBoolField(L, opts, "populated", false)));
    }

    // nextdesk({ step, cycle, create, populated, max }) / prevdesk(...)
    // Deprecated cyclevdesks/backcyclevdesks are the same with cycle = true.
    template <int DIRECTION, bool DEFAULT_CYCLE>
    int luaRelativeDesk(lua_State* L) {
        const int  opts      = optTable(L, 1);
        const int  step      = optStepField(L, opts);
        const bool cycle     = optBoolField(L, opts, "cycle", DEFAULT_CYCLE);
        const bool create    = optBoolField(L, opts, "create", false);
        const bool populated = optPopulatedField(L, opts);
        const int  max       = optMaxField(L, opts);
        return pushResult(L, Actions::relativeDesk(DIRECTION * step, cycle, create, populated, max));
    }

    // movetodesk(desk, { window, follow })
    // Deprecated movetodesksilent is the same with follow = false.
    template <bool DEFAULT_FOLLOW>
    int luaMoveToDesk(lua_State* L) {
        std::string desk   = checkDesk(L, 1);
        const int   opts   = optTable(L, 2);
        std::string window = optStringField(L, opts, "window");
        const bool  follow = optBoolField(L, opts, "follow", DEFAULT_FOLLOW);
        // Legacy form: movetodesk("2,title:kitty")
        if (window.empty())
            if (auto comma = desk.find(','); comma != std::string::npos) {
                window = trim(desk.substr(comma + 1));
                desk   = desk.substr(0, comma);
            }
        return pushResult(L, Actions::moveToDesk(manager->resolveDeskId(desk), window, follow));
    }

    // movetolastdesk({ window, follow })
    // Deprecated movetolastdesksilent is the same with follow = false.
    template <bool DEFAULT_FOLLOW>
    int luaMoveToLastDesk(lua_State* L) {
        // Legacy form: movetolastdesk("title:kitty")
        if (lua_type(L, 1) == LUA_TSTRING)
            return pushResult(L, Actions::moveToDesk(manager->lastDeskId(), trim(lua_tostring(L, 1)), DEFAULT_FOLLOW));

        const int  opts   = optTable(L, 1);
        const auto window = optStringField(L, opts, "window");
        const bool follow = optBoolField(L, opts, "follow", DEFAULT_FOLLOW);
        return pushResult(L, Actions::moveToDesk(manager->lastDeskId(), window, follow));
    }

    // movetonextdesk({ window, follow, step, cycle, create, populated, max }) / movetoprevdesk(...)
    // Deprecated *silent variants are the same with follow = false.
    template <int DIRECTION, bool DEFAULT_FOLLOW>
    int luaMoveToRelativeDesk(lua_State* L) {
        // Legacy form: movetonextdesk("1,title:kitty")
        if (lua_type(L, 1) == LUA_TSTRING) {
            std::string arg   = lua_tostring(L, 1);
            const bool  cycle = extractBool(arg);
            return pushResult(L, Actions::moveToDesk(manager->relativeDeskId(DIRECTION, cycle, false, config.cyclePopulatedOnly->value()), trim(arg), DEFAULT_FOLLOW));
        }

        const int  opts      = optTable(L, 1);
        const auto window    = optStringField(L, opts, "window");
        const bool follow    = optBoolField(L, opts, "follow", DEFAULT_FOLLOW);
        const int  step      = optStepField(L, opts);
        const bool cycle     = optBoolField(L, opts, "cycle", false);
        const bool create    = optBoolField(L, opts, "create", false);
        const bool populated = optPopulatedField(L, opts);
        const int  max       = optMaxField(L, opts);
        return pushResult(L, Actions::moveToDesk(manager->relativeDeskId(DIRECTION * step, cycle, create, populated, max), window, follow));
    }

    // vdeskreset(desk?)
    int luaResetDesk(lua_State* L) {
        return pushResult(L, Actions::resetDesk(optDesk(L, 1).value_or("")));
    }

    // Lua match keys <-> sticky rule properties (same keys as hl.window_rule's match).
    const std::vector<std::pair<std::string, std::string>>& stickyKeys() {
        static const std::vector<std::pair<std::string, std::string>> keys = {
            {"class", CLASS},
            {"title", TITLE},
            {"initial_class", INITIAL_CLASS},
            {"initial_title", INITIAL_TITLE},
        };
        return keys;
    }

    std::optional<std::string> stickyProperty(const std::string& key) {
        for (const auto& [luaKey, property] : stickyKeys()) {
            if (luaKey == key)
                return property;
        }
        return std::nullopt;
    }

    std::string stickyKey(const std::string& property) {
        for (const auto& [luaKey, prop] : stickyKeys()) {
            if (prop == property)
                return luaKey;
        }
        return property;
    }

    // stickyrule("window,desk") or stickyrule({ match = { class = ..., title = ..., ... }, desk = ... })
    int luaStickyRule(lua_State* L) {
        if (lua_type(L, 1) == LUA_TSTRING)
            return pushResult(L, Actions::addStickyRule(lua_tostring(L, 1)));
        if (!lua_istable(L, 1))
            throw SArgError(std::format("bad argument #1 (string or table expected, got {})", luaL_typename(L, 1)));

        StickyApps::SStickyRule rule;
        rule.follow = optBoolField(L, 1, "follow", true);

        lua_getfield(L, 1, "desk");
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            throw SArgError("bad option 'desk' (vdesk id or name required)");
        }
        const auto desk = checkDesk(L, lua_gettop(L));
        lua_pop(L, 1);

        lua_getfield(L, 1, "match");
        if (!lua_istable(L, -1)) {
            const std::string got = luaL_typename(L, -1);
            lua_pop(L, 1);
            throw SArgError(std::format("bad option 'match' (table expected, got {})", got));
        }
        const int match = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, match)) {
            // key at -2, value at -1
            if (lua_type(L, -2) != LUA_TSTRING || lua_type(L, -1) != LUA_TSTRING) {
                lua_pop(L, 3);
                throw SArgError("bad option 'match' (expected string keys and string values)");
            }
            const std::string key = lua_tostring(L, -2);
            const auto        property = stickyProperty(key);
            if (!property) {
                lua_pop(L, 3);
                throw SArgError(std::format("bad match key '{}' (expected class, title, initial_class or initial_title)", key));
            }
            StickyApps::SStickyCondition condition;
            const auto                   error = StickyApps::makeCondition(*property, lua_tostring(L, -1), condition);
            if (!error.empty()) {
                lua_pop(L, 3);
                throw SArgError(std::format("bad match key '{}' ({})", key, error));
            }
            rule.conditions.push_back(std::move(condition));
            lua_pop(L, 1);
        }
        lua_pop(L, 1);

        if (rule.conditions.empty())
            throw SArgError("bad option 'match' (needs at least one of class, title, initial_class, initial_title)");

        rule.vdesk = manager->resolveDeskId(desk);
        if (rule.vdesk < 1)
            throw SArgError(std::format("bad option 'desk' (invalid vdesk '{}')", desk));

        stickyRules.push_back(rule);
        return pushResult(L, {});
    }

    // set_names({ [1] = "coding", [2] = "web" })  or  set_names({ "coding", "web" })
    int luaSetNames(lua_State* L) {
        if (!lua_istable(L, 1))
            throw SArgError(std::format("bad argument #1 (table expected, got {})", luaL_typename(L, 1)));

        std::unordered_map<int, std::string> names;
        lua_pushnil(L);
        while (lua_next(L, 1)) {
            if (!lua_isinteger(L, -2) || lua_tointeger(L, -2) < 1 || lua_tointeger(L, -2) > MAX_VDESK_ID || lua_type(L, -1) != LUA_TSTRING) {
                lua_pop(L, 2);
                throw SArgError(std::format("bad argument #1 (expected vdesk ids from 1 to {} as keys and names as values)", MAX_VDESK_ID));
            }
            const auto id   = static_cast<int>(lua_tointeger(L, -2));
            const auto name = trim(lua_tostring(L, -1));
            if (name.empty()) {
                lua_pop(L, 2);
                throw SArgError(std::format("bad argument #1 (empty name for vdesk {})", id));
            }
            if (isNumeric(name)) {
                lua_pop(L, 2);
                throw SArgError(std::format("bad argument #1 (name '{}' for vdesk {} is a number, which always means a vdesk id)", name, id));
            }
            names[id] = name;
            lua_pop(L, 1);
        }

        // A name must point at one vdesk only, or lookups by name would be ambiguous.
        std::unordered_map<std::string, int> seen;
        for (const auto& [id, name] : names) {
            if (auto [it, inserted] = seen.try_emplace(name, id); !inserted)
                throw SArgError(std::format("bad argument #1 (name '{}' given to vdesks {} and {})", name, std::min(id, it->second), std::max(id, it->second)));
        }

        Actions::setNames(names);
        return pushResult(L, {});
    }

    // ---- queries ----------------------------------------------------------

    // get_active_vdesk() -> desk
    int luaGetActiveVdesk(lua_State* L) {
        auto info = manager->deskInfo(manager->activeVdesk()->id);
        if (!info) {
            lua_pushnil(L);
            return 1;
        }
        pushDesk(L, *info);
        return 1;
    }

    // get_last_vdesk() -> desk | nil
    int luaGetLastVdesk(lua_State* L) {
        const int last = manager->lastDeskId();
        auto      info = last > 0 ? manager->deskInfo(last) : std::nullopt;
        if (!info) {
            lua_pushnil(L);
            return 1;
        }
        pushDesk(L, *info);
        return 1;
    }

    // get_vdesk(desk) -> desk | nil
    int luaGetVdesk(lua_State* L) {
        const int id   = manager->resolveDeskId(checkDesk(L, 1), false);
        auto      info = id > 0 ? manager->deskInfo(id) : std::nullopt;
        if (!info) {
            lua_pushnil(L);
            return 1;
        }
        pushDesk(L, *info);
        return 1;
    }

    // get_names() -> { [id] = name, ... }  (same shape as set_names takes)
    int luaGetNames(lua_State* L) {
        lua_newtable(L);
        for (const auto& [id, name] : manager->vdeskNamesMap) {
            // vdesks without a name are just called by their id
            if (name == std::to_string(id))
                continue;
            lua_pushstring(L, name.c_str());
            lua_rawseti(L, -2, id);
        }
        return 1;
    }

    // get_stickyrules() -> { { match = { class = ..., ... }, desk = id }, ... }  (same shape as stickyrule takes)
    int luaGetStickyRules(lua_State* L) {
        lua_createtable(L, stickyRules.size(), 0);
        for (size_t i = 0; i < stickyRules.size(); i++) {
            const auto& rule = stickyRules[i];
            lua_createtable(L, 0, 2);
            lua_createtable(L, 0, rule.conditions.size());
            for (const auto& condition : rule.conditions)
                setField(L, stickyKey(condition.property).c_str(), condition.value);
            lua_setfield(L, -2, "match");
            setField(L, "desk", rule.vdesk);
            setBoolField(L, "follow", rule.follow);
            lua_rawseti(L, -2, i + 1);
        }
        return 1;
    }

    // get_windows(desk?) -> { { address, class, title, initial_class, initial_title, workspace, monitor, pid, floating, focused }, ... }
    // The windows on the workspaces of `desk` (default: the active vdesk).
    int luaGetWindows(lua_State* L) {
        const auto desk = optDesk(L, 1);
        const int  id   = desk ? manager->resolveDeskId(*desk, false) : manager->activeVdesk()->id;
        lua_newtable(L);
        if (id < 1 || !manager->vdesksMap.contains(id))
            return 1;

        const auto& vdesk   = manager->vdesksMap[id];
        const auto  focused = Desktop::focusState()->window();
        int         n       = 0;
        for (const auto& window : Desktop::windowState()->windows()) {
            if (!window || !window->mapped() || !window->m_workspace)
                continue;
            const auto workspaceId = workspaceNumericID(window->m_workspace);
            if (workspaceId == INVALID_WORKSPACEID || !vdesk->isWorkspaceOnActiveLayout(workspaceId))
                continue;
            const auto monitor = window->m_monitor.lock();
            lua_createtable(L, 0, 10);
            // Same format as `hyprctl clients`; usable as a selector: "address:" .. w.address
            setField(L, "address", std::format("0x{:x}", reinterpret_cast<uintptr_t>(window.get())));
            setField(L, "class", window->metadata().appID());
            setField(L, "title", window->metadata().title());
            setField(L, "initial_class", window->metadata().initialAppID());
            setField(L, "initial_title", window->metadata().initialTitle());
            setField(L, "workspace", (lua_Integer)workspaceId);
            setField(L, "monitor", monitor ? monitor->m_name : std::string{});
            setField(L, "pid", (lua_Integer)window->backend().pid());
            setBoolField(L, "floating", window->isFloating());
            setBoolField(L, "focused", window == focused);
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    }

    // get_config() -> { names, cycleworkspaces, cycle_populated_only, rememberlayout, notifyinit, verbose_logging, monitor_order }
    // The options as the plugin uses them: rememberlayout is read once, when the plugin loads.
    int luaGetConfig(lua_State* L) {
        auto optString = [L](const char* key, const std::string& value) {
            if (value.empty() || value == "unset")
                return; // left out = not set
            setField(L, key, value);
        };
        lua_createtable(L, 0, 7);
        optString("names", config.names->value());
        setBoolField(L, "cycleworkspaces", config.cycleWorkspaces->value());
        setBoolField(L, "cycle_populated_only", config.cyclePopulatedOnly->value());
        setField(L, "rememberlayout", manager->conf == RememberLayoutConf::none ? REMEMBER_NONE : manager->conf == RememberLayoutConf::monitors ? REMEMBER_MONITORS : REMEMBER_SIZE);
        setBoolField(L, "notifyinit", config.notifyInit->value());
        setBoolField(L, "verbose_logging", config.verboseLogging->value());
        optString("monitor_order", config.monitorOrder->value());
        return 1;
    }

    // get_monitors() -> { { name, description, id, workspace, focused }, ... }
    // The monitors the plugin manages, in the order it lays vdesks out on them
    // (after monitor_order): the first entry is "screen 1".
    int luaGetMonitors(lua_State* L) {
        const auto monitors = currentlyEnabledMonitors();
        const auto focused  = Desktop::focusState()->monitor();
        lua_createtable(L, monitors.size(), 0);
        for (size_t i = 0; i < monitors.size(); i++) {
            const auto& monitor = monitors[i];
            lua_createtable(L, 0, 5);
            setField(L, "name", monitor->m_name);
            setField(L, "description", monitorDesc(monitor));
            setField(L, "id", (lua_Integer)monitor->m_id);
            setField(L, "workspace", (lua_Integer)workspaceNumericID(monitor->m_activeWorkspace));
            setBoolField(L, "focused", monitor == focused);
            lua_rawseti(L, -2, i + 1);
        }
        return 1;
    }

    // get_version() -> { major, minor, patch, string }
    int luaGetVersion(lua_State* L) {
        lua_createtable(L, 0, 4);
        setField(L, "major", (lua_Integer)PLUGIN_VERSION.major);
        setField(L, "minor", (lua_Integer)PLUGIN_VERSION.minor);
        setField(L, "patch", (lua_Integer)PLUGIN_VERSION.patch);
        setField(L, "string", std::string{PLUGIN_VERSION.string});
        return 1;
    }

    // get_vdesks() -> { desk, ... }
    int luaGetVdesks(lua_State* L) {
        const auto infos = manager->deskInfos();
        lua_createtable(L, infos.size(), 0);
        for (size_t i = 0; i < infos.size(); i++) {
            pushDesk(L, infos[i]);
            lua_rawseti(L, -2, i + 1);
        }
        return 1;
    }

    // get_layout(desk?) -> { id, name, monitors = { { name, description, id, workspace }, ... } } | nil
    int luaGetLayout(lua_State* L) {
        const auto desk = optDesk(L, 1);
        const int  id   = desk ? manager->resolveDeskId(*desk, false) : manager->activeVdesk()->id;
        if (id < 1 || !manager->vdesksMap.contains(id)) {
            lua_pushnil(L);
            return 1;
        }

        const auto entries = manager->layoutInfo(id);
        lua_createtable(L, 0, 3);
        setField(L, "id", id);
        setField(L, "name", manager->vdesksMap[id]->name);
        lua_createtable(L, entries.size(), 0);
        for (size_t i = 0; i < entries.size(); i++) {
            lua_createtable(L, 0, 4);
            setField(L, "name", entries[i].monitor);
            setField(L, "description", entries[i].description);
            setField(L, "id", entries[i].monitorId);
            setField(L, "workspace", (lua_Integer)entries[i].workspace);
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "monitors");
        return 1;
    }
}

void registerLuaBindings(HANDLE handle) {
    if (!Config::mgr() || Config::mgr()->type() != Config::CONFIG_LUA)
        return;

    auto add = [handle](const std::string& name, PLUGIN_LUA_FN fn) {
        if (!HyprlandAPI::addLuaFunction(handle, NAMESPACE, name, fn))
            printLog(std::format("Failed to register lua function {}", name), Log::ERR);
    };

    // Actions
    add(VDESK_DISPATCH_STR, guarded<luaVdesk>);
    add(LASTDESK_DISPATCH_STR, guarded<luaLastDesk>);
    add(NEXTDESK_DISPATCH_STR, guarded<luaRelativeDesk<1, false>>);
    add(PREVDESK_DISPATCH_STR, guarded<luaRelativeDesk<-1, false>>);
    add(MOVETODESK_DISPATCH_STR, guarded<luaMoveToDesk<true>>);
    add(MOVETOLASTDESK_DISPATCH_STR, guarded<luaMoveToLastDesk<true>>);
    add(MOVETONEXTDESK_DISPATCH_STR, guarded<luaMoveToRelativeDesk<1, true>>);
    add(MOVETOPREVDESK_DISPATCH_STR, guarded<luaMoveToRelativeDesk<-1, true>>);
    add(RESET_VDESK_DISPATCH_STR, guarded<luaResetDesk>);
    add(STICKY_RULES_KEYW, guarded<luaStickyRule>);
    add("set_names", guarded<luaSetNames>);

    // Queries
    add("get_active_vdesk", guarded<luaGetActiveVdesk>);
    add("get_last_vdesk", guarded<luaGetLastVdesk>);
    add("get_vdesk", guarded<luaGetVdesk>);
    add("get_vdesks", guarded<luaGetVdesks>);
    add("get_layout", guarded<luaGetLayout>);
    add("get_names", guarded<luaGetNames>);
    add("get_stickyrules", guarded<luaGetStickyRules>);
    add("get_windows", guarded<luaGetWindows>);
    add("get_version", guarded<luaGetVersion>);
    add("get_config", guarded<luaGetConfig>);
    add("get_monitors", guarded<luaGetMonitors>);

    // Deprecated aliases, kept so existing configs keep working.
    add(CYCLEVDESK_DISPATCH_STR, guarded<luaRelativeDesk<1, true>>);
    add(BACKCYCLE_DISPATCH_STR, guarded<luaRelativeDesk<-1, true>>);
    add(MOVETODESKSILENT_DISPATCH_STR, guarded<luaMoveToDesk<false>>);
    add(MOVETOLASTDESKSILENT_DISPATCH_STR, guarded<luaMoveToLastDesk<false>>);
    add(MOVETONEXTDESKSILENT_DISPATCH_STR, guarded<luaMoveToRelativeDesk<1, false>>);
    add(MOVETOPREVDESKSILENT_DISPATCH_STR, guarded<luaMoveToRelativeDesk<-1, false>>);

    // Events: hl.on("virtual_desktops.vdesk_changed", function(id, name, previous) ... end)
    using CCustomEvent = Event::CEventBus::CCustomEvent;
    auto event         = makeShared<CCustomEvent>(CHANGED_EVENT, std::vector<CCustomEvent::eType>{CCustomEvent::TYPE_INT, CCustomEvent::TYPE_STRING, CCustomEvent::TYPE_INT});
    if (HyprlandAPI::addEvent(handle, event))
        vdeskChangedEvent = event;
    else
        printLog(std::format("Failed to register lua event {}", CHANGED_EVENT), Log::ERR);
}

void unregisterLuaBindings(HANDLE handle) {
    if (!vdeskChangedEvent)
        return;
    HyprlandAPI::removeEvent(handle, CHANGED_EVENT);
    vdeskChangedEvent.reset();
}

// Hyprland (0.57.2, and main as of 2026-12) recreates its Lua event handler on
// every config reload, and the new handler only learns about plugin events
// added *after* it was created. Our event is added once, at plugin load, so
// without this `hl.on("virtual_desktops.vdesk_changed", ...)` subscriptions
// would silently never fire. Re-announce the event to the new handler.
void reannounceLuaEvents() {
    if (vdeskChangedEvent)
        Event::bus()->m_events.pluginEventAdded.emit(vdeskChangedEvent);
}

void emitVdeskChanged(int id, const std::string& name, int previous) {
    if (!vdeskChangedEvent)
        return;
    if (auto ret = vdeskChangedEvent->emit({id, name, previous}); !ret)
        printLog(std::format("Failed to emit {}: {}", CHANGED_EVENT, ret.error()), Log::ERR);
}
