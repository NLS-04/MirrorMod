// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/**
 * The game versions the mod knows the addresses for.
 *
 * Every address inside the game's executable is given once per version, in this order. Each group of hooks picks the
 * version whose code matches its signatures, so a version is recognised by its code rather than by its version number.
 * Supporting a new version means adding it here and an address to every Rva.
 */
namespace GameVersions {
    enum Id : size_t {
        V3_290_1_0,
        V3_300_0_0,
        Count
    };

    constexpr const char* c_Names[Count] = {
        "3.290.1.0",
        "3.300.0.0",
    };

    /** An address relative to the game's module, one per known version. */
    using Rva = std::array<uintptr_t, Count>;
}
