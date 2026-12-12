// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/SceneEvents.h"

#include "core/GameHooks.h"
#include "core/GameMemory.h"

#include <atomic>

namespace {
    AddressGroup g_Addresses("scene");

    // The function raising the engine's named events, and the name it receives. The pattern of the name is its text.
    GameAddress g_RaiseEventAddress(
        g_Addresses, "named event dispatcher", { 0xF0F7C0, 0xF16060, 0xF16420, 0xF145F0 },
        "48 89 5C 24 08 57 48 83 EC 30 0F 10 05 ? ? ? ? 4C 8B 41 48 48 8B FA 48 8B D9 0F 11 44 24 20"
    );
    GameAddress g_LoadScreenGoneName(
        g_Addresses, "name LoadScreenGone", { 0x1D4D370, 0x1D55970, 0x1D55980, 0x1D4AEA0 },
        "4C 6F 61 64 53 63 72 65 65 6E 47 6F 6E 65 00", 0, GameAddress::Kind::Constant
    );

    constexpr size_t c_ZStringChars = 0x8;

    // Long enough for the 20 frames the game waits at 30 frames per second.
    constexpr uint64_t c_LoadScreenTimeoutMs = 1000;

    using RaiseEvent_t = void*(__fastcall*)(void*, const void*);

    RaiseEvent_t g_RaiseEvent = nullptr;
    const char* g_LoadScreenGoneChars = nullptr;
    std::atomic<bool> g_LoadScreenGone = false;

    void* __fastcall RaiseEventDetour(void* p_This, const void* p_Name) {
        // The engine passes the literal itself, so the address identifies the event.
        if (GameMemory::Read<const char*>(p_Name, c_ZStringChars) == g_LoadScreenGoneChars) {
            g_LoadScreenGone = true;
        }

        return g_RaiseEvent(p_This, p_Name);
    }

    const GameHooks::Site c_Sites[] = {
        { &g_RaiseEventAddress, reinterpret_cast<void*>(&RaiseEventDetour), reinterpret_cast<void**>(&g_RaiseEvent) },
    };

    GameHooks::HookSet g_Hooks(c_Sites);
}

bool SceneEvents::Prepare(void* p_Module, std::string* p_Error) {
    if (g_Hooks.IsPrepared()) {
        return true;
    }

    if (!g_Addresses.Resolve(p_Module, p_Error)) {
        return false;
    }

    g_LoadScreenGoneChars = g_LoadScreenGoneName.In<const char*>(p_Module);
    return g_Hooks.Prepare(p_Module, p_Error);
}

bool SceneEvents::Install(std::string* p_Error) {
    return g_Hooks.Enable(p_Error);
}

void SceneEvents::Uninstall() {
    g_Hooks.Remove();
}

void SceneEvents::Reset() {
    g_LoadScreenGone = false;
}

bool SceneEvents::LoadScreenGone() {
    return g_LoadScreenGone;
}

bool SceneEvents::IsGameVisible(bool p_LoadScreenGone, uint64_t p_PlayingMs) {
    return p_LoadScreenGone || p_PlayingMs >= c_LoadScreenTimeoutMs;
}
