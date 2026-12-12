// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

// Checks every address and pattern against the game's real executable, which is only read and never run. Set
// MIRRORMOD_GAME_EXE to its path. It has to be the build named by c_Tested.

#include "TestSupport.h"

#include "core/GameAddress.h"
#include "core/Log.h"
#include "diagnostics/UiTrace.h"
#include "game/SceneEvents.h"
#include "game/ShoulderSwap.h"
#include "hud/HudMirror.h"

#include <windows.h>

#include <cstring>
#include <format>
#include <fstream>
#include <sstream>
#include <string>

namespace {
    constexpr int c_Skipped = 77;
    // The newest Steam build. The Epic Games builds come from the verbose logs of players, since there is no executable here.
    constexpr size_t c_Tested = GameVersions::Steam_3_300_1_0;

    const IMAGE_NT_HEADERS* Headers(const uint8_t* p_Module) {
        return reinterpret_cast<const IMAGE_NT_HEADERS*>(p_Module + reinterpret_cast<const IMAGE_DOS_HEADER*>(p_Module)->e_lfanew);
    }

    /**
     * A copy of the game with everything moved by p_Shift, like a build the mod does not know. Only distances inside the
     * module are used, and they stay the same because code and data move together.
     */
    uint8_t* MakeBuild(const uint8_t* p_Game, uint32_t p_Shift) {
        const IMAGE_NT_HEADERS* s_Headers = Headers(p_Game);
        auto* s_Build = static_cast<uint8_t*>(
            VirtualAlloc(nullptr, s_Headers->OptionalHeader.SizeOfImage + size_t { p_Shift }, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)
        );

        memcpy(s_Build, p_Game, s_Headers->OptionalHeader.SizeOfHeaders);
        IMAGE_SECTION_HEADER* s_Sections = IMAGE_FIRST_SECTION(const_cast<IMAGE_NT_HEADERS*>(Headers(s_Build)));

        for (int i = 0; i < s_Headers->FileHeader.NumberOfSections; ++i) {
            const uint32_t s_Rva = s_Sections[i].VirtualAddress;
            memcpy(s_Build + s_Rva + p_Shift, p_Game + s_Rva, s_Sections[i].Misc.VirtualSize);
            s_Sections[i].VirtualAddress = s_Rva + p_Shift;
        }

        return s_Build;
    }

    void Uninstall() {
        HudMirror::Uninstall();
        UiTrace::Uninstall();
        SceneEvents::Uninstall();
    }

    void CheckBuild(uint8_t* p_Build, uint32_t p_Shift, const char* p_Name) {
        std::string s_Error;
        const uint64_t s_Begin = GetTickCount64();

        Check(HudMirror::Prepare(p_Build, &s_Error), std::format("{}: the HUD can be hooked {}", p_Name, s_Error));
        Check(HudMirror::GetMapError().empty(), std::format("{}: the maps can be hooked {}", p_Name, HudMirror::GetMapError()));
        Check(UiTrace::Prepare(p_Build, &s_Error), std::format("{}: the UI trace can be hooked {}", p_Name, s_Error));
        Check(SceneEvents::Prepare(p_Build, &s_Error), std::format("{}: the load screen event can be hooked {}", p_Name, s_Error));
        Check(ShoulderSwap::IsCompatible(p_Build, &s_Error), std::format("{}: the shoulder swap is compatible {}", p_Name, s_Error));

        printf("[INFO] %s: took %llu ms\n", p_Name, GetTickCount64() - s_Begin);

        for (const AddressGroup* s_Group : AddressGroup::All()) {
            for (const GameAddress* s_Address : s_Group->GetAddresses()) {
                const uintptr_t s_Expected = s_Address->GetKnownRva(c_Tested) + p_Shift;
                Check(
                    s_Address->GetRva() == s_Expected,
                    std::format("{}: {}: {} is at {:#x}, found {:#x}", p_Name, s_Group->GetName(), s_Address->GetLabel(), s_Expected, s_Address->GetRva())
                );
            }
        }

        Uninstall();
    }

    /** Runs the game's own code for the picture-in-picture, in a level that loads before the mirror is first switched on. */
    void CheckPip(uint8_t* p_Build) {
        uint8_t* s_Function = nullptr;

        for (const AddressGroup* s_Group : AddressGroup::All()) {
            for (const GameAddress* s_Address : s_Group->GetAddresses()) {
                if (strcmp(s_Address->GetLabel(), "picture-in-picture viewport") == 0) {
                    s_Function = p_Build + s_Address->GetRva();
                }
            }
        }

        // The function stores the rectangle in its object and ends with a jump to the renderer, which does not exist here.
        constexpr size_t c_JumpToRenderer = 0x5F;
        constexpr size_t c_StoredRect = 0xB8;

        if (s_Function == nullptr || s_Function[c_JumpToRenderer] != 0xE9) {
            Check(false, "the picture-in-picture function ends with a jump");
            return;
        }

        s_Function[c_JumpToRenderer] = 0xC3;

        alignas(16) uint8_t s_Pip[0x100] {};
        alignas(16) const float s_Rect[4] = { 46.f, 46.f, 432.f, 240.f };
        const auto s_StoredX = [&] {
            float s_X = 0.f;
            memcpy(&s_X, s_Pip + c_StoredRect, sizeof(s_X));
            return s_X;
        };

        std::string s_Error;
        Check(HudMirror::Prepare(p_Build, &s_Error) && HudMirror::WatchPip(&s_Error), "the picture-in-picture is watched with the mirror off " + s_Error);

        reinterpret_cast<void(__fastcall*)(void*, const float*)>(s_Function)(s_Pip, s_Rect);
        HudMirror::RefreshPip();
        Check(s_StoredX() == 46.f, "and stays where the game puts it");

        Check(HudMirror::Install(p_Build, &s_Error), "the other hooks follow when the mirror is switched on " + s_Error);
        HudMirror::SetActive(true);
        HudMirror::RefreshPip();
        Check(s_StoredX() == 46.f, "nothing moves until the renderer knows the width of the screen");

        HudMirror::SetScreenWidth(1920);
        HudMirror::RefreshPip();
        Check(s_StoredX() == 1442.f, "then the picture-in-picture moves, although the level was loaded before");

        HudMirror::SetActive(false);
        HudMirror::RefreshPip();
        Check(s_StoredX() == 46.f, "and back when the mirror is switched off");

        HudMirror::Uninstall();
    }

    size_t CountLines(const std::string& p_Text, const char* p_End) {
        std::istringstream s_Lines(p_Text);
        std::string s_Line;
        size_t s_Count = 0;

        while (std::getline(s_Lines, s_Line)) {
            s_Count += s_Line.find("DEBUG address") != std::string::npos && s_Line.ends_with(p_End);
        }

        return s_Count;
    }
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);

    wchar_t s_Path[MAX_PATH] {};

    if (GetEnvironmentVariableW(L"MIRRORMOD_GAME_EXE", s_Path, MAX_PATH) == 0) {
        printf("[SKIP] MIRRORMOD_GAME_EXE is not set\n");
        return c_Skipped;
    }

    // Maps the file the way it would be loaded, without running any of it.
    const auto* s_Game = reinterpret_cast<const uint8_t*>(LoadLibraryExW(s_Path, nullptr, DONT_RESOLVE_DLL_REFERENCES));

    if (s_Game == nullptr) {
        printf("[FAIL] The executable could not be mapped: %lu\n", GetLastError());
        return 1;
    }

    wchar_t s_Temp[MAX_PATH] {};
    GetTempPathW(MAX_PATH, s_Temp);
    const std::wstring s_LogPath = std::wstring(s_Temp) + L"MirrorAddressTest.log";
    Log::Open(s_LogPath, nullptr);

    size_t s_AddressCount = 0;

    for (const AddressGroup* s_Group : AddressGroup::All()) {
        s_AddressCount += s_Group->GetAddresses().size();
    }

    printf("[INFO] %zu addresses in %zu groups\n", s_AddressCount, AddressGroup::All().size());

    CheckBuild(MakeBuild(s_Game, 0), 0, GameVersions::c_Names[c_Tested]);
    Log::SetVerbose(true);
    AddressGroup::LogAllDetails();
    Log::SetVerbose(false);

    constexpr uint32_t c_Shift = 0x10000;
    uint8_t* s_Unknown = MakeBuild(s_Game, c_Shift);
    CheckBuild(s_Unknown, c_Shift, "unknown build");
    Log::SetVerbose(true);
    AddressGroup::LogAllDetails();
    Log::SetVerbose(false);

    // One function of the maps differs.
    for (const AddressGroup* s_Group : AddressGroup::All()) {
        for (const GameAddress* s_Address : s_Group->GetAddresses()) {
            if (strcmp(s_Address->GetLabel(), "map update") == 0) {
                s_Unknown[s_Address->GetRva()] ^= 0xFF;
            }
        }
    }

    std::string s_Error;
    Check(HudMirror::Prepare(s_Unknown, &s_Error), "without the maps, the rest of the HUD still works");
    Check(HudMirror::GetMapError().find("1 of") != std::string::npos && HudMirror::GetMapError().ends_with(": map update"), HudMirror::GetMapError());
    Log::SetVerbose(true);
    AddressGroup::LogAllDetails();
    Uninstall();
    Log::Close();

    std::stringstream s_Log;
    s_Log << std::ifstream(s_LogPath).rdbuf();
    const std::string s_Text = s_Log.str();

    Check(CountLines(s_Text, "by RVA.") == s_AddressCount, "the verbose log says which addresses were found by RVA");
    Check(CountLines(s_Text, "by pattern.") == 2 * s_AddressCount - 1, "which by pattern");
    Check(CountLines(s_Text, "no match.") == 1, "and which not at all");
    printf("%s", s_Text.c_str());

    CheckPip(s_Unknown);

    DeleteFileW(s_LogPath.c_str());
    return Finish();
}
