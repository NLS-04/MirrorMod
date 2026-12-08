// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/GamePlatform.h"

#include <windows.h>

#include <appmodel.h>

GamePlatform::Id GamePlatform::Detect() {
    if (GetModuleHandleW(L"EOSSDK-Win64-Shipping.dll")) {
        return Id::Epic;
    }

    if (GetModuleHandleW(L"steam_api64.dll")) {
        return Id::Steam;
    }

    // Games from the Microsoft Store and the Game Pass run as a package.
    UINT32 s_Length = 0;

    if (GetCurrentPackageFullName(&s_Length, nullptr) == ERROR_INSUFFICIENT_BUFFER) {
        return Id::Microsoft;
    }

    return Id::Unknown;
}

const char* GamePlatform::Name(Id p_Platform) {
    switch (p_Platform) {
        case Id::Steam: return "Steam";
        case Id::Epic: return "Epic Games";
        case Id::Microsoft: return "Microsoft Store";
        default: return "unknown launcher";
    }
}
