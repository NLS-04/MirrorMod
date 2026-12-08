// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/**
 * The launcher the running game belongs to. Each one has a build of its own, with the same version number but the code at
 * other addresses, so a log is hard to read without it. Nothing in the mod depends on it, see GameVersions.
 */
namespace GamePlatform {
    enum class Id { Unknown, Steam, Epic, Microsoft };

    /** Only reliable once the engine runs, because the launchers are told apart by the libraries the game has loaded. */
    Id Detect();

    const char* Name(Id p_Platform);
}
