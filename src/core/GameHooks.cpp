// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/GameHooks.h"

#include "core/Log.h"

#include <windows.h>

#include <MinHook.h>

#include <format>
#include <mutex>

namespace {
    // MinHook has one global state, but several parts of the mod install hooks at different times.
    std::mutex g_MinHookMutex;
    int g_MinHookUsers = 0;

    MH_STATUS AcquireMinHook() {
        std::scoped_lock s_Lock(g_MinHookMutex);

        if (g_MinHookUsers == 0) {
            if (const MH_STATUS s_Status = MH_Initialize(); s_Status != MH_OK) {
                return s_Status;
            }
        }

        ++g_MinHookUsers;
        return MH_OK;
    }

    void ReleaseMinHook() {
        std::scoped_lock s_Lock(g_MinHookMutex);

        if (--g_MinHookUsers == 0) {
            MH_Uninitialize();
        }
    }

    bool Fail(std::string* p_Error, std::string p_Message) {
        if (p_Error) {
            *p_Error = std::move(p_Message);
        }

        return false;
    }
}

bool GameHooks::HookSet::Prepare(void* p_Module, std::string* p_Error) {
    if (IsPrepared()) {
        return true;
    }

    for (const Site& s_Site : m_Sites) {
        if (s_Site.m_Address->GetRva() == 0) {
            return Fail(p_Error, std::format("The address of {} is not resolved", s_Site.m_Address->GetLabel()));
        }
    }

    if (const MH_STATUS s_Status = AcquireMinHook(); s_Status != MH_OK) {
        return Fail(p_Error, std::format("MH_Initialize failed: {}", MH_StatusToString(s_Status)));
    }

    m_Module = static_cast<uint8_t*>(p_Module);

    for (const Site& s_Site : m_Sites) {
        if (const MH_STATUS s_Status = MH_CreateHook(Target(s_Site), s_Site.m_Detour, s_Site.m_Original); s_Status != MH_OK) {
            RemoveCreatedHooks();
            ReleaseMinHook();
            m_Module = nullptr;
            return Fail(p_Error, std::format("Could not create the hook on {}: {}", s_Site.m_Address->GetLabel(), MH_StatusToString(s_Status)));
        }
    }

    return true;
}

bool GameHooks::HookSet::Enable(std::string* p_Error) {
    if (m_Enabled) {
        return true;
    }

    if (!IsPrepared()) {
        return Fail(p_Error, "The hooks were not prepared");
    }

    for (const Site& s_Site : m_Sites) {
        MH_QueueEnableHook(Target(s_Site));
    }

    if (const MH_STATUS s_Status = MH_ApplyQueued(); s_Status != MH_OK) {
        return Fail(p_Error, std::format("MH_ApplyQueued failed: {}", MH_StatusToString(s_Status)));
    }

    m_Enabled = true;
    return true;
}

void GameHooks::HookSet::Remove() {
    if (!IsPrepared()) {
        return;
    }

    if (m_Enabled) {
        for (const Site& s_Site : m_Sites) {
            MH_QueueDisableHook(Target(s_Site));
        }

        if (const MH_STATUS s_Status = MH_ApplyQueued(); s_Status != MH_OK) {
            Log::Warning("hooks", "Disabling hooks failed: {}", MH_StatusToString(s_Status));
        }
    }

    RemoveCreatedHooks();
    ReleaseMinHook();
    m_Enabled = false;
    m_Module = nullptr;
}

void GameHooks::HookSet::RemoveCreatedHooks() const {
    for (const Site& s_Site : m_Sites) {
        MH_RemoveHook(Target(s_Site));
    }
}
