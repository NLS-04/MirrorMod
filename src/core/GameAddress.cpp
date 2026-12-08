// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/GameAddress.h"

#include "core/GameMemory.h"
#include "core/Log.h"

#include <windows.h>

#include <format>
#include <span>

namespace {
    constexpr const char* c_Log = "address";

    /** The headers of a module, or null if it has none, as in the tests. */
    const IMAGE_NT_HEADERS* Headers(const uint8_t* p_Module) {
        const auto* s_Dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(p_Module);

        if (s_Dos->e_magic != IMAGE_DOS_SIGNATURE) {
            return nullptr;
        }

        const auto* s_Headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(p_Module + s_Dos->e_lfanew);
        return s_Headers->Signature == IMAGE_NT_SIGNATURE ? s_Headers : nullptr;
    }

    std::span<const IMAGE_SECTION_HEADER> Sections(const uint8_t* p_Module) {
        const IMAGE_NT_HEADERS* s_Headers = Headers(p_Module);

        if (s_Headers == nullptr) {
            return {};
        }

        return { IMAGE_FIRST_SECTION(s_Headers), s_Headers->FileHeader.NumberOfSections };
    }

    bool IsCode(const IMAGE_SECTION_HEADER& p_Section) {
        return (p_Section.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0;
    }

    bool IsInData(const uint8_t* p_Module, uintptr_t p_Rva) {
        for (const IMAGE_SECTION_HEADER& s_Section : Sections(p_Module)) {
            if (p_Rva >= s_Section.VirtualAddress && p_Rva < uintptr_t { s_Section.VirtualAddress } + s_Section.Misc.VirtualSize) {
                return !IsCode(s_Section);
            }
        }

        return false;
    }
}

AddressGroup::AddressGroup(const char* p_Name) : m_Name(p_Name) {
    Registry().push_back(this);
}

AddressGroup::~AddressGroup() {
    std::erase(Registry(), this);
}

std::vector<AddressGroup*>& AddressGroup::Registry() {
    // Inside a function, because the groups in other files register themselves before main.
    static std::vector<AddressGroup*> s_Groups;
    return s_Groups;
}

const std::vector<AddressGroup*>& AddressGroup::All() {
    return Registry();
}

size_t AddressGroup::FindKnownVersion(const uint8_t* p_Module) const {
    for (size_t s_Version = 0; s_Version < GameVersions::Count; ++s_Version) {
        bool s_Confirmed = false;
        bool s_Refuted = false;

        for (const GameAddress* s_Address : m_Addresses) {
            if (s_Address->CanBeConfirmed()) {
                const bool s_Matches = s_Address->m_Pattern.Matches(p_Module + s_Address->m_Known[s_Version], s_Address->m_ConfirmedSize);
                s_Confirmed |= s_Matches;
                s_Refuted |= !s_Matches;
            }
        }

        if (s_Confirmed && !s_Refuted) {
            return s_Version;
        }
    }

    return GameVersions::Count;
}

bool AddressGroup::Resolve(const void* p_Module, std::string* p_Error) {
    const auto* s_Module = static_cast<const uint8_t*>(p_Module);
    const size_t s_Version = FindKnownVersion(s_Module);

    m_Details.clear();

    if (s_Version < GameVersions::Count) {
        for (GameAddress* s_Address : m_Addresses) {
            s_Address->m_Rva = s_Address->m_Known[s_Version];
            m_Details.push_back(std::format("{} at {:#x}, by RVA", s_Address->m_Label, s_Address->m_Rva));
        }

        Log::Info(c_Log, "{}: {} addresses by RVA, the build is {}.", m_Name, m_Addresses.size(), GameVersions::c_Names[s_Version]);
        LogDetails();
        return true;
    }

    const uint64_t s_Begin = GetTickCount64();
    std::string s_Missing;
    size_t s_MissingCount = 0;

    for (GameAddress* s_Address : m_Addresses) {
        const int s_Matches = s_Address->Search(s_Module);

        if (s_Matches == 1) {
            m_Details.push_back(std::format("{} at {:#x}, by pattern", s_Address->m_Label, s_Address->m_Rva));
            continue;
        }

        m_Details.push_back(
            std::format("{} not found: no RVA matches, and the pattern has {}", s_Address->m_Label, s_Matches == 0 ? "no match" : "several matches")
        );
        s_Missing += std::format("{}{}", s_MissingCount == 0 ? "" : ", ", s_Address->m_Label);
        ++s_MissingCount;
    }

    Log::Info(
        c_Log, "{}: {} of {} addresses by pattern in {} ms, the build is not a known one.", m_Name, m_Addresses.size() - s_MissingCount,
        m_Addresses.size(), GetTickCount64() - s_Begin
    );
    LogDetails();

    if (s_MissingCount == 0) {
        return true;
    }

    // A part of the mod never runs with only some of its addresses.
    for (GameAddress* s_Address : m_Addresses) {
        s_Address->m_Rva = 0;
    }

    if (p_Error) {
        *p_Error = std::format("The code does not match this game version, {} of {} addresses are missing: {}", s_MissingCount, m_Addresses.size(), s_Missing);
    }

    return false;
}

void AddressGroup::LogDetails() const {
    for (const std::string& s_Detail : m_Details) {
        Log::Debug(c_Log, "{}: {}.", m_Name, s_Detail);
    }
}

void AddressGroup::LogAllDetails() {
    for (const AddressGroup* s_Group : All()) {
        s_Group->LogDetails();
    }
}

GameAddress::GameAddress(
    AddressGroup& p_Group, const char* p_Label, const GameVersions::Rva& p_Known, const CodePattern& p_Pattern, ptrdiff_t p_Offset, Kind p_Kind,
    size_t p_ConfirmedSize
) :
    m_Label(p_Label),
    m_Known(p_Known),
    m_Pattern(p_Pattern),
    m_Offset(p_Offset),
    m_Kind(p_Kind),
    m_ConfirmedSize(p_ConfirmedSize) {
    p_Group.m_Addresses.push_back(this);
}

int GameAddress::Search(const uint8_t* p_Module) {
    const bool s_InCode = m_Kind != Kind::Constant;
    const uint8_t* s_First = nullptr;
    int s_Matches = 0;

    m_Rva = 0;

    for (const IMAGE_SECTION_HEADER& s_Section : Sections(p_Module)) {
        if (IsCode(s_Section) != s_InCode) {
            continue;
        }

        s_Matches += m_Pattern.Find(p_Module + s_Section.VirtualAddress, s_Section.Misc.VirtualSize, &s_First);

        if (s_Matches > 1) {
            return 2;
        }
    }

    if (s_Matches == 0) {
        return 0;
    }

    const uint8_t* s_Found = s_First + m_Offset;

    if (m_Kind == Kind::Reference) {
        // The distance counts from the next instruction, and it is the last part of its own.
        s_Found += sizeof(int32_t) + GameMemory::Read<int32_t>(s_Found, 0);

        if (!IsInData(p_Module, s_Found - p_Module)) {
            return 0;
        }
    }

    m_Rva = s_Found - p_Module;
    return 1;
}
