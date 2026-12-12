// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/ShoulderSwap.h"

#include "core/GameAddress.h"
#include "core/GameMemory.h"
#include "core/Log.h"

#include <cstdint>

using GameMemory::Read;
using GameMemory::Write;

namespace {
    constexpr const char* c_Log = "shoulder";

    // ZHitman5.
    constexpr size_t c_HeroFlags = 0xE28;
    constexpr size_t c_HeroMainCamera = 0x13B0;
    constexpr uint64_t c_HeroFlagOtherShoulder = 0x100;

    // ZHM5MainCamera.
    constexpr size_t c_MainCameraThirdPerson = 0x2D8;

    // ZHM53rdPersonCamera. The side is a byte, its current position a float from 0 to 1 that blends towards the side.
    constexpr size_t c_CameraBlendPending = 0x771;
    constexpr size_t c_CameraBlendDuration = 0x828;
    constexpr size_t c_CameraBlendElapsed = 0x82C;
    constexpr size_t c_CameraBlendStart = 0x830;
    constexpr size_t c_CameraSide = 0x834;
    constexpr size_t c_CameraSidePosition = 0x8DC;

    AddressGroup g_Addresses("shoulder");

    // The end of the game's own swap handler, which contains every offset of the camera used here. It is never called or
    // hooked, but finding it unchanged proves the offsets, so all of it is compared in a known build too.
    GameAddress g_SwapCode(
        g_Addresses, "shoulder swap code", { 0x2FE8D3, 0x318C53, 0x300DE3, 0x300723 },
        "48 8B 83 B0 13 00 00 48 8B 88 D8 02 00 00 0F B6 81 34 08 00 00 84 C0 C6 81 71 07 00 00 00 41 0F 94 C0 41 3A "
        "C0 74 40 48 8B 41 10 C7 81 28 08 00 00 00 00 80 3F 48 8B 90 80 02 00 00 48 85 D2 74 09 8B 42 28 89 81 28 08 "
        "00 00 8B 81 DC 08 00 00 89 81 30 08 00 00 44 88 81 34 08 00 00 C7 81 2C 08 00 00 00 00 00 00",
        0, GameAddress::Kind::Code, CodePattern::c_MaxSize
    );

    Log::Budget g_SwapLines(24);

    const uint8_t* ThirdPersonCamera(const void* p_Hero) {
        const auto* s_MainCamera = p_Hero ? Read<const uint8_t*>(p_Hero, c_HeroMainCamera) : nullptr;
        return s_MainCamera ? Read<const uint8_t*>(s_MainCamera, c_MainCameraThirdPerson) : nullptr;
    }
}

bool ShoulderSwap::IsCompatible(const void* p_Module, std::string* p_Error) {
    return g_Addresses.Resolve(p_Module, p_Error);
}

bool ShoulderSwap::GetState(const void* p_Hero, State* p_State) {
    const uint8_t* s_Camera = ThirdPersonCamera(p_Hero);

    if (s_Camera == nullptr) {
        return false;
    }

    p_State->m_Side = Read<uint8_t>(s_Camera, c_CameraSide) != 0;
    p_State->m_Position = Read<float>(s_Camera, c_CameraSidePosition);
    return true;
}

bool ShoulderSwap::WasReset(bool p_ExpectedSide, const State& p_State) {
    return !p_ExpectedSide && p_State.m_Side && p_State.m_Position == 1.f;
}

ShoulderSwap::Plan ShoulderSwap::PlanSwap(bool p_ModEnabled, bool p_Wanted, bool p_Swapped, bool p_WasReset) {
    const bool s_Swapped = p_Swapped && !p_WasReset;
    const bool s_Wanted = p_Wanted && (p_ModEnabled || !p_WasReset);

    return { s_Wanted != s_Swapped, s_Wanted, s_Wanted };
}

bool ShoulderSwap::Swap(void* p_Hero) {
    auto* s_Camera = const_cast<uint8_t*>(ThirdPersonCamera(p_Hero));

    if (s_Camera == nullptr) {
        return false;
    }

    const bool s_NewSide = Read<uint8_t>(s_Camera, c_CameraSide) == 0;
    const float s_Target = s_NewSide ? 1.f : 0.f;

    Write<uint64_t>(p_Hero, c_HeroFlags, Read<uint64_t>(p_Hero, c_HeroFlags) ^ c_HeroFlagOtherShoulder);

    // What the game does on a key press, except that the blend starts where it would end.
    Write<uint8_t>(s_Camera, c_CameraBlendPending, 0);
    Write<float>(s_Camera, c_CameraBlendElapsed, Read<float>(s_Camera, c_CameraBlendDuration));
    Write<float>(s_Camera, c_CameraBlendStart, s_Target);
    Write<uint8_t>(s_Camera, c_CameraSide, s_NewSide ? 1 : 0);
    Write<float>(s_Camera, c_CameraSidePosition, s_Target);

    return true;
}

void ShoulderSwap::Controller::FollowMirror(bool p_Enabled) {
    m_Wanted = p_Enabled;
}

void ShoulderSwap::Controller::OnSceneLoading() {
    m_Swapped = false;
    m_LevelStarting = true;
}

void ShoulderSwap::Controller::Update(void* p_Hero, bool p_ModEnabled) {
    State s_State;

    // The camera may not exist yet in the first frames of a level, so this is simply tried again next frame.
    if (!GetState(p_Hero, &s_State)) {
        return;
    }

    if (m_LevelStarting.exchange(false)) {
        m_Wanted = p_ModEnabled;
    }

    // The game puts its camera back on the default shoulder at some points, most of all when a level's intro ends.
    const bool s_WasReset = m_Swapped && WasReset(m_ExpectedSide, s_State);
    const Plan s_Plan = PlanSwap(p_ModEnabled, m_Wanted, m_Swapped, s_WasReset);

    m_Wanted = s_Plan.m_Wanted;
    m_Swapped = s_Plan.m_Swapped;

    if (s_Plan.m_Swap) {
        Swap(p_Hero);
        GetState(p_Hero, &s_State);

        if (Log::IsVerbose() && g_SwapLines.Take()) {
            Log::Debug(c_Log, "Camera moved to side {} ({}).", s_State.m_Side, s_WasReset ? "the game had reset it" : "mirror state changed");
        }
    }

    m_ExpectedSide = s_State.m_Side;
}
