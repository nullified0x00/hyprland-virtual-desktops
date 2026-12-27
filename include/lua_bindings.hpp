#pragma once
#include <plugins/PluginAPI.hpp>

#include <string>

void registerLuaBindings(HANDLE handle);
void unregisterLuaBindings(HANDLE handle);
// Call after every config reload, see the definition.
void reannounceLuaEvents();
// Emits the `virtual_desktops.vdesk_changed` Lua event (no-op without Lua config).
void emitVdeskChanged(int id, const std::string& name, int previous);
