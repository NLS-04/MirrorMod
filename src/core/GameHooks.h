// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/GameAddress.h"

#include <cstdint>
#include <span>
#include <string>

/**
 * Detours on functions inside the game's executable, at addresses that an AddressGroup has resolved.
 *
 * Creating and enabling are separate steps. Trampolines have to be close to the game's code, and the game's own
 * allocations use up that address space while it runs, so hooks should be created as early as possible. That is safe
 * under the loader lock. Enabling is not, because it suspends the other threads.
 */
namespace GameHooks {
    struct Site {
        const GameAddress* m_Address;
        void* m_Detour;
        void** m_Original;
    };

    class HookSet {
    public:
        explicit HookSet(std::span<const Site> p_Sites) : m_Sites(p_Sites) {}

        /** Creates the hooks. Their addresses have to be resolved. */
        bool Prepare(void* p_Module, std::string* p_Error);
        bool Enable(std::string* p_Error);
        void Remove();

        bool IsPrepared() const { return m_Module != nullptr; }
        bool IsEnabled() const { return m_Enabled; }

    private:
        void* Target(const Site& p_Site) const { return m_Module + p_Site.m_Address->GetRva(); }
        void RemoveCreatedHooks() const;

        std::span<const Site> m_Sites;
        uint8_t* m_Module = nullptr;
        bool m_Enabled = false;
    };
}
