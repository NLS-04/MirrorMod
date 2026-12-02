// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/GameHooks.h"

#include "core/Log.h"

#include <windows.h>

#include <MinHook.h>

#include <cstring>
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

    std::string VersionMismatch(const char* p_Label, uintptr_t p_Rva) {
        return std::format("{} at {:#x} does not match this game version", p_Label, p_Rva);
    }

    bool SiteMatches(const uint8_t* p_Base, const GameHooks::Site& p_Site, size_t p_Version) {
        return GameHooks::CodeMatches(p_Base + p_Site.m_Rva[p_Version], p_Site.m_Signature, p_Site.m_SignatureSize);
    }

    /** The first site whose code does not match the version. */
    const GameHooks::Site* FirstMismatch(const uint8_t* p_Base, std::span<const GameHooks::Site> p_Sites, size_t p_Version) {
        for (const GameHooks::Site& s_Site : p_Sites) {
            if (!SiteMatches(p_Base, s_Site, p_Version)) {
                return &s_Site;
            }
        }

        return nullptr;
    }
}

bool GameHooks::CodeMatches(const void* p_Code, const uint8_t* p_Signature, size_t p_Size) {
    __try {
        return memcmp(p_Code, p_Signature, p_Size) == 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

size_t GameHooks::FindVersion(const void* p_Module, std::span<const Site> p_Sites) {
    const auto* s_Base = static_cast<const uint8_t*>(p_Module);

    for (size_t s_Version = 0; s_Version < GameVersions::Count; ++s_Version) {
        if (FirstMismatch(s_Base, p_Sites, s_Version) == nullptr) {
            return s_Version;
        }
    }

    return c_AnyVersion;
}

bool GameHooks::ResolveImports(void* p_Module, std::span<const Import> p_Imports, size_t p_Version, std::string* p_Error) {
    auto* s_Base = static_cast<uint8_t*>(p_Module);

    if (p_Version >= GameVersions::Count) {
        return Fail(p_Error, "No game version was chosen for the imports");
    }

    for (const Import& s_Import : p_Imports) {
        if (!CodeMatches(s_Base + s_Import.m_Rva[p_Version], s_Import.m_Signature, c_SignatureSize)) {
            return Fail(p_Error, VersionMismatch(s_Import.m_Label, s_Import.m_Rva[p_Version]));
        }
    }

    for (const Import& s_Import : p_Imports) {
        *s_Import.m_Address = s_Base + s_Import.m_Rva[p_Version];
    }

    return true;
}

bool GameHooks::HookSet::Prepare(void* p_Module, std::string* p_Error, size_t p_Version) {
    if (IsPrepared()) {
        return true;
    }

    auto* s_Base = static_cast<uint8_t*>(p_Module);
    const size_t s_Version = p_Version < GameVersions::Count ? p_Version : FindVersion(s_Base, m_Sites);

    if (s_Version >= GameVersions::Count) {
        // Named after the newest version, the one an unknown version is most likely to be closest to.
        const size_t s_Newest = GameVersions::Count - 1;
        const Site* s_Site = FirstMismatch(s_Base, m_Sites, s_Newest);
        return Fail(p_Error, s_Site ? VersionMismatch(s_Site->m_Label, s_Site->m_Rva[s_Newest]) : "No game version matches");
    }

    if (const Site* s_Site = FirstMismatch(s_Base, m_Sites, s_Version)) {
        return Fail(p_Error, VersionMismatch(s_Site->m_Label, s_Site->m_Rva[s_Version]));
    }

    if (const MH_STATUS s_Status = AcquireMinHook(); s_Status != MH_OK) {
        return Fail(p_Error, std::format("MH_Initialize failed: {}", MH_StatusToString(s_Status)));
    }

    m_Module = s_Base;
    m_Version = s_Version;

    for (const Site& s_Site : m_Sites) {
        if (const MH_STATUS s_Status = MH_CreateHook(Target(s_Site), s_Site.m_Detour, s_Site.m_Original); s_Status != MH_OK) {
            RemoveCreatedHooks();
            ReleaseMinHook();
            m_Module = nullptr;
            m_Version = c_AnyVersion;
            return Fail(p_Error, std::format("Could not create the hook on {}: {}", s_Site.m_Label, MH_StatusToString(s_Status)));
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
    m_Version = c_AnyVersion;
}

void GameHooks::HookSet::RemoveCreatedHooks() const {
    for (const Site& s_Site : m_Sites) {
        MH_RemoveHook(Target(s_Site));
    }
}
