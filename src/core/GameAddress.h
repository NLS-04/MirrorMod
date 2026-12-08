// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/CodePattern.h"
#include "core/GameVersions.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class GameAddress;

/**
 * The addresses one part of the mod needs. They are resolved together, and either all of them or none.
 *
 * First the known builds are tried, see GameVersions. If none of them is the running one, every address is searched for
 * by its pattern. Only a single match counts, because an address that might be the wrong one can crash the game.
 */
class AddressGroup {
public:
    explicit AddressGroup(const char* p_Name);
    ~AddressGroup();

    AddressGroup(const AddressGroup&) = delete;
    AddressGroup& operator=(const AddressGroup&) = delete;

    bool Resolve(const void* p_Module, std::string* p_Error);

    const char* GetName() const { return m_Name; }
    const std::vector<GameAddress*>& GetAddresses() const { return m_Addresses; }

    /** Every group of the mod. */
    static const std::vector<AddressGroup*>& All();

    /**
     * Writes to the verbose log how each address of every group was found. Groups are resolved while the game starts,
     * before anyone can switch the verbose log on, so the details are kept for that moment.
     */
    static void LogAllDetails();

private:
    friend class GameAddress;

    static std::vector<AddressGroup*>& Registry();

    /** The first known build in which every address that can be confirmed is, or Count. */
    size_t FindKnownVersion(const uint8_t* p_Module) const;
    void LogDetails() const;

    const char* m_Name;
    std::vector<GameAddress*> m_Addresses;
    std::vector<std::string> m_Details;
};

/** A place inside the game's executable. It belongs to a group, which resolves it. */
class GameAddress {
public:
    enum class Kind {
        /** Code at an offset from the start of the pattern. */
        Code,

        /** Data used by the code in the pattern. The offset is the one of the 32 bit distance ending that instruction. */
        Reference,

        /** Constant data, which the pattern describes itself. */
        Constant
    };

    /** How much of a pattern is compared at a known address. The rest was only checked against the newest build. */
    static constexpr size_t c_ConfirmedSize = 16;

    GameAddress(
        AddressGroup& p_Group, const char* p_Label, const GameVersions::Rva& p_Known, const CodePattern& p_Pattern, ptrdiff_t p_Offset = 0,
        Kind p_Kind = Kind::Code, size_t p_ConfirmedSize = c_ConfirmedSize
    );

    GameAddress(const GameAddress&) = delete;
    GameAddress& operator=(const GameAddress&) = delete;

    const char* GetLabel() const { return m_Label; }
    uintptr_t GetKnownRva(size_t p_Version) const { return m_Known[p_Version]; }

    /** Relative to the game's module, or 0 as long as the group is not resolved. No code or data of the game is at 0. */
    uintptr_t GetRva() const { return m_Rva; }

    template <typename T>
    T In(void* p_Module) const {
        return reinterpret_cast<T>(static_cast<uint8_t*>(p_Module) + m_Rva);
    }

private:
    friend class AddressGroup;

    /**
     * Only an address the pattern starts at can be confirmed in a known build. The others are trusted along with the
     * ones in their group that can.
     */
    bool CanBeConfirmed() const { return m_Offset == 0 && m_Kind != Kind::Reference; }

    /** Sets the address from the pattern and returns the number of matches, see CodePattern::Find. */
    int Search(const uint8_t* p_Module);

    const char* m_Label;
    GameVersions::Rva m_Known;
    CodePattern m_Pattern;
    ptrdiff_t m_Offset;
    Kind m_Kind;
    size_t m_ConfirmedSize;
    uintptr_t m_Rva = 0;
};
