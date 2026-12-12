// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/**
 * The builds of the game the mod knows the addresses for.
 *
 * Every address inside the game's executable is given once per build, in this order. Each group of addresses picks the
 * build whose code matches, so a build is recognised by its code rather than by its version number or launcher. That is
 * why this is one flat list: the same version from another launcher is simply another entry.
 *
 * A build that is not listed is searched for the addresses, see GameAddress. Listing it saves that search. The order
 * does not matter, since no two builds have the same code at all of a group's addresses.
 */
namespace GameVersions {
    enum Id : size_t {
        Steam_3_290_1_0,
        Steam_3_300_0_0,
        Steam_3_300_1_0,
        Epic_3_300_1_0,
        Count
    };

    constexpr const char* c_Names[Count] = {
        "3.290.1.0 (Steam)",
        "3.300.0.0 (Steam)",
        "3.300.1.0 (Steam)",
        "3.300.1.0 (Epic Games)",
    };

    /** An address relative to the game's module, one per known build. */
    using Rva = std::array<uintptr_t, Count>;
}
