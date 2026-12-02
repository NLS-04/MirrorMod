// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/GameVersions.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

/**
 * Detours on functions inside the game's executable.
 *
 * Every address is specific to one game version, so each comes with the first bytes of the function. A set of hooks
 * takes the known version for which all of its signatures match, see GameVersions. If there is none, the whole set is
 * refused: an unknown version stays untouched.
 *
 * Creating and enabling are separate steps. Trampolines have to be close to the game's code, and the game's own
 * allocations use up that address space while it runs, so hooks should be created as early as possible. That is safe
 * under the loader lock. Enabling is not, because it suspends the other threads.
 */
namespace GameHooks {
    constexpr size_t c_SignatureSize = 16;

    /** Lets Prepare choose among all known versions. */
    constexpr size_t c_AnyVersion = GameVersions::Count;

    struct Site {
        const char* m_Label;
        GameVersions::Rva m_Rva;
        uint8_t m_Signature[c_SignatureSize];
        void* m_Detour;
        void** m_Original;

        /** Fewer bytes are compared for a function whose first instructions hold an address that moves between versions. */
        size_t m_SignatureSize = c_SignatureSize;
    };

    /** A function of the game that is called directly. */
    struct Import {
        const char* m_Label;
        GameVersions::Rva m_Rva;
        uint8_t m_Signature[c_SignatureSize];
        void** m_Address;
    };

    bool CodeMatches(const void* p_Code, const uint8_t* p_Signature, size_t p_Size);

    /** The first known version in which every site's code matches, or c_AnyVersion if there is none. */
    size_t FindVersion(const void* p_Module, std::span<const Site> p_Sites);

    /** Verifies all imports for the given version, then fills in their addresses. */
    bool ResolveImports(void* p_Module, std::span<const Import> p_Imports, size_t p_Version, std::string* p_Error);

    class HookSet {
    public:
        explicit HookSet(std::span<const Site> p_Sites) : m_Sites(p_Sites) {}

        /** Creates the hooks for the version whose code matches, or only checks the given one. */
        bool Prepare(void* p_Module, std::string* p_Error, size_t p_Version = c_AnyVersion);
        bool Enable(std::string* p_Error);
        void Remove();

        bool IsPrepared() const { return m_Module != nullptr; }
        bool IsEnabled() const { return m_Enabled; }

        /** The version the hooks were prepared for. Only valid once IsPrepared. */
        size_t GetVersion() const { return m_Version; }

    private:
        void* Target(const Site& p_Site) const { return m_Module + p_Site.m_Rva[m_Version]; }
        void RemoveCreatedHooks() const;

        std::span<const Site> m_Sites;
        uint8_t* m_Module = nullptr;
        size_t m_Version = c_AnyVersion;
        bool m_Enabled = false;
    };
}
