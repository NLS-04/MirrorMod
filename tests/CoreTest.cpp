// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

// Standalone check of the shared parts of the mod: key names, the log and the refusal of unknown game versions.

#include "TestSupport.h"

#include "core/CodePattern.h"
#include "core/GameAddress.h"
#include "core/GameHooks.h"
#include "core/GamePlatform.h"
#include "core/Hotkey.h"
#include "core/Log.h"
#include "core/VtableHook.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace {
    std::string ReadAll(const std::wstring& p_Path) {
        std::ifstream s_File(p_Path);
        std::stringstream s_Stream;
        s_Stream << s_File.rdbuf();
        return s_Stream.str();
    }

    bool Contains(const std::string& p_Text, const std::string& p_Needle) {
        return p_Text.find(p_Needle) != std::string::npos;
    }

    int g_SinkCalls = 0;
    std::string g_SinkText;

    void Sink(Log::Level, const std::string& p_Text) {
        ++g_SinkCalls;
        g_SinkText = p_Text;
    }

    void TestKeyNames() {
        Check(Hotkey::KeyName(VK_F7) == "F7", "function keys have names");
        Check(Hotkey::KeyName('M') == "M" && Hotkey::KeyName('4') == "4", "letters and digits name themselves");
        Check(Hotkey::KeyName(VK_NUMPAD3) == "Numpad3", "numpad keys have names");
        Check(Hotkey::KeyName(VK_PRIOR) == "PageUp", "named keys have readable names");
        Check(Hotkey::KeyName(VK_LBUTTON).empty(), "mouse buttons cannot be bound");
        Check(Hotkey::KeyName(VK_ESCAPE).empty(), "Escape stays free for cancelling");
        Check(Hotkey::KeyName(VK_SHIFT).empty() && Hotkey::KeyName(VK_LCONTROL).empty(), "modifiers cannot be bound");
        Check(Hotkey::KeyName(VK_OEM_5).empty(), "punctuation keys, which depend on the layout, cannot be bound");

        Check(Hotkey::ParseKeyName("F7") == VK_F7, "a name gives its key");
        Check(Hotkey::ParseKeyName("f7") == VK_F7, "in any case");
        Check(Hotkey::ParseKeyName("pageup") == VK_PRIOR, "also for named keys");
        Check(!Hotkey::ParseKeyName("").has_value(), "an empty name is no key");
        Check(!Hotkey::ParseKeyName("NotAKey").has_value(), "an unknown name is no key");

        bool s_RoundTrip = true;

        for (int s_Key = 1; s_Key < 255; ++s_Key) {
            const std::string s_Name = Hotkey::KeyName(s_Key);
            s_RoundTrip &= s_Name.empty() || Hotkey::ParseKeyName(s_Name) == s_Key;
        }

        Check(s_RoundTrip, "every name leads back to its key");
    }

    void TestPressDetector() {
        Hotkey::PressDetector s_Detector;

        Check(!s_Detector.Update(false, true), "nothing held is no press");
        Check(s_Detector.Update(true, true), "holding a key is a press");
        Check(!s_Detector.Update(true, true), "keeping it held is not another one");
        Check(!s_Detector.Update(false, true), "releasing it is none");
        Check(s_Detector.Update(true, true), "pressing it again is");
        s_Detector.Update(false, true);
        Check(!s_Detector.Update(true, false), "a press that is not accepted does not count");
        Check(!s_Detector.Update(true, true), "and does not fire later while the key stays held");
    }

    void TestCapture() {
        Hotkey::Capture s_Capture;
        Check(!s_Capture.IsActive(), "a capture starts out idle");
        Check(!s_Capture.Update(VK_F8).has_value(), "and ignores keys then");

        s_Capture.Start();
        Check(s_Capture.IsActive(), "it can be started");
        Check(!s_Capture.Update(VK_SPACE).has_value(), "a key still held from before does not count");
        Check(!s_Capture.Update(std::nullopt).has_value(), "releasing it starts the listening");
        Check(s_Capture.Update(VK_F8) == VK_F8, "the next key is chosen");
        Check(!s_Capture.IsActive(), "which ends the capture");

        s_Capture.Start();
        s_Capture.Update(std::nullopt);
        s_Capture.Cancel();
        Check(!s_Capture.IsActive() && !s_Capture.Update(VK_F8).has_value(), "a cancelled capture takes no key");
    }

    void TestLog() {
        Log::Budget s_Budget(2);
        Check(s_Budget.Take() && s_Budget.Take(), "a budget lets its lines through");
        Check(!s_Budget.Take() && !s_Budget.Take(), "and no more than that");

        wchar_t s_Temp[MAX_PATH] {};
        GetTempPathW(MAX_PATH, s_Temp);
        const std::wstring s_Path = std::wstring(s_Temp) + L"MirrorCoreTest.log";

        Log::Info("early", "written before the file was open: {}", 1);
        Log::Warning("early", "an early warning");

        Log::Open(s_Path, &Sink);
        Check(g_SinkCalls == 1 && g_SinkText == "early: an early warning", "early warnings reach the console once it exists");

        Log::Debug("test", "hidden {}", 1);
        Log::SetVerbose(true);
        Log::Debug("test", "shown {}", 2);
        Log::SetVerbose(false);
        Log::Info("test", "plain info");
        Log::Error("render", "something failed: {:#x}", 0x80004005u);
        Check(g_SinkCalls == 2 && g_SinkText == "render: something failed: 0x80004005", "errors reach the console, info does not");

        Log::Close();
        const std::string s_Text = ReadAll(s_Path);

        Check(Contains(s_Text, "written before the file was open: 1"), "lines from before Open are kept");
        Check(!Contains(s_Text, "hidden"), "debug lines are dropped unless verbose");
        Check(Contains(s_Text, "shown 2"), "and written when verbose");
        Check(std::regex_search(s_Text, std::regex(R"(\d\d:\d\d:\d\d\.\d\d\d ERROR render   something failed)")), "a line has time, level, component and message");

        DeleteFileW(s_Path.c_str());
    }

    void TestPattern() {
        const uint8_t s_Code[] = { 0x90, 0x48, 0x8B, 0x0D, 0x11, 0x22, 0x33, 0x44, 0xFF, 0x50, 0x68, 0x90 };
        const CodePattern s_Pattern("48 8B 0D ? ? ? ? FF 50 68");
        const uint8_t* s_First = nullptr;

        Check(s_Pattern.GetSize() == 10, "a question mark counts as one byte");
        Check(s_Pattern.Matches(s_Code + 1) && !s_Pattern.Matches(s_Code), "a pattern matches at its place only");
        Check(s_Pattern.Find(s_Code, sizeof(s_Code), &s_First) == 1 && s_First == s_Code + 1, "and is found there");
        Check(s_Pattern.Find(s_Code, 11, &s_First) == 1 && s_Pattern.Find(s_Code, 10, &s_First) == 0, "up to the last byte, but not beyond it");
        Check(s_Pattern.Find(s_Code, 3, &s_First) == 0, "a range shorter than the pattern has no match");

        std::vector<uint8_t> s_Twice(s_Code, s_Code + sizeof(s_Code));
        s_Twice.insert(s_Twice.end(), s_Code, s_Code + sizeof(s_Code));
        s_Twice.insert(s_Twice.end(), s_Code, s_Code + sizeof(s_Code));
        Check(s_Pattern.Find(s_Twice.data(), s_Twice.size(), &s_First) == 2, "more than one match is reported");

        const uint8_t s_Zeroes[4] {};
        Check(CodePattern("00 00").Find(s_Zeroes, sizeof(s_Zeroes), &s_First) == 2, "matches may overlap");

        // Every place must be tried, whatever the search skips.
        const uint8_t s_Repeated[] = { 0xAA, 0xAA, 0xAA, 0xAB, 0xAA, 0xAA, 0xAC };
        Check(CodePattern("AA AA AB").Find(s_Repeated, sizeof(s_Repeated), &s_First) == 1 && s_First == s_Repeated + 1, "a repeated start hides no match");

        const auto* s_Unreadable = reinterpret_cast<const uint8_t*>(0x10);
        Check(!s_Pattern.Matches(s_Unreadable) && s_Pattern.Find(s_Unreadable, 0x100, &s_First) == 0, "unreadable memory does not match, and does not crash");
    }

    constexpr uintptr_t c_FakeCode = 0x1000;
    constexpr uintptr_t c_FakeData = 0x2000;

    /** A module with a section of code and one of data, and nothing in them. */
    std::vector<uint8_t> MakeFakeModule() {
        std::vector<uint8_t> s_Module(0x3000);

        auto* s_Dos = reinterpret_cast<IMAGE_DOS_HEADER*>(s_Module.data());
        s_Dos->e_magic = IMAGE_DOS_SIGNATURE;
        s_Dos->e_lfanew = 0x80;

        auto* s_Headers = reinterpret_cast<IMAGE_NT_HEADERS*>(s_Module.data() + s_Dos->e_lfanew);
        s_Headers->Signature = IMAGE_NT_SIGNATURE;
        s_Headers->FileHeader.NumberOfSections = 2;
        s_Headers->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER);

        IMAGE_SECTION_HEADER* s_Sections = IMAGE_FIRST_SECTION(s_Headers);
        s_Sections[0].VirtualAddress = c_FakeCode;
        s_Sections[0].Misc.VirtualSize = 0x1000;
        s_Sections[0].Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
        s_Sections[1].VirtualAddress = c_FakeData;
        s_Sections[1].Misc.VirtualSize = 0x1000;
        s_Sections[1].Characteristics = IMAGE_SCN_MEM_READ;
        return s_Module;
    }

    void TestAddresses() {
        // The last known build has the function at 0x1140, and the others somewhere else.
        GameVersions::Rva s_FunctionRva;
        GameVersions::Rva s_InsideRva;
        GameVersions::Rva s_DataRva;

        for (size_t i = 0; i < GameVersions::Count; ++i) {
            const uintptr_t s_Moved = (GameVersions::Count - 1 - i) * 0x40;
            s_FunctionRva[i] = 0x1140 + s_Moved;
            s_InsideRva[i] = 0x1147 + s_Moved;
            s_DataRva[i] = 0x2100 + s_Moved;
        }

        AddressGroup s_Group("test");
        GameAddress s_Function(s_Group, "test function", s_FunctionRva, "48 89 5C 24 08 57 E8 ? ? ? ? 48 8B 0D ? ? ? ? C3");
        GameAddress s_Inside(s_Group, "test return", s_InsideRva, "57 E8 ? ? ? ? 48 8B 0D", 6);
        GameAddress s_Data(s_Group, "test data", s_DataRva, "48 8B 0D ? ? ? ? C3", 3, GameAddress::Kind::Reference);
        GameAddress s_Text(s_Group, "test text", s_DataRva, "54 65 78 74 00", 0, GameAddress::Kind::Constant);

        // The function calls something and loads from 0x2180.
        const auto s_Place = [](std::vector<uint8_t>& p_Module, uintptr_t p_Rva, uintptr_t p_TextRva) {
            uint8_t s_Code[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0xE8, 1, 2, 3, 4, 0x48, 0x8B, 0x0D, 0, 0, 0, 0, 0xC3 };
            const auto s_Distance = static_cast<int32_t>(0x2180 - (p_Rva + 18));
            memcpy(s_Code + 14, &s_Distance, sizeof(s_Distance));
            memcpy(p_Module.data() + p_Rva, s_Code, sizeof(s_Code));
            memcpy(p_Module.data() + p_TextRva, "Text", 5);
        };

        std::string s_Error;
        const size_t s_Newest = GameVersions::Count - 1;

        std::vector<uint8_t> s_Known = MakeFakeModule();
        s_Place(s_Known, s_FunctionRva[s_Newest], s_DataRva[s_Newest]);
        Check(s_Group.Resolve(s_Known.data(), &s_Error), "a known build is recognised by its code");
        Check(s_Function.GetRva() == 0x1140 && s_Inside.GetRva() == 0x1147 && s_Data.GetRva() == 0x2100, "and every address is the listed one");
        Check(s_Function.In<uint8_t*>(s_Known.data()) == s_Known.data() + 0x1140, "which is relative to the module");

        std::vector<uint8_t> s_Unknown = MakeFakeModule();
        s_Place(s_Unknown, 0x1777, 0x2345);
        Check(s_Group.Resolve(s_Unknown.data(), &s_Error), "an unknown build is searched");
        Check(s_Function.GetRva() == 0x1777 && s_Inside.GetRva() == 0x1777 + 11, "which finds functions and places inside them");
        Check(s_Data.GetRva() == 0x2180, "and the data an instruction uses");
        Check(s_Text.GetRva() == 0x2345, "and constants");

        // The second function makes three patterns ambiguous, but not the text.
        s_Place(s_Unknown, 0x1888, 0x2345);
        Check(!s_Group.Resolve(s_Unknown.data(), &s_Error), "a pattern with several matches is refused");
        Check(Contains(s_Error, "3 of 4") && Contains(s_Error, "test function") && !Contains(s_Error, "test text"), "the error names what is missing");
        Check(s_Function.GetRva() == 0 && s_Text.GetRva() == 0, "and the addresses that were found are dropped");

        // The distance leads into the code, so the instruction cannot be the one that was meant.
        std::vector<uint8_t> s_Strange = MakeFakeModule();
        s_Place(s_Strange, 0x1777, 0x2345);
        memset(s_Strange.data() + 0x1777 + 14, 0, 4);
        Check(!s_Group.Resolve(s_Strange.data(), &s_Error) && Contains(s_Error, "1 of 4") && Contains(s_Error, "test data"), "a reference has to lead to data");

        std::vector<uint8_t> s_Empty(0x3000);
        Check(!s_Group.Resolve(s_Empty.data(), &s_Error) && Contains(s_Error, "4 of 4") && Contains(s_Error, "does not match"), "a module without the code is refused");

        int s_Target = 0;
        void* s_Original = nullptr;
        const GameHooks::Site s_Sites[] = { { &s_Function, &s_Target, &s_Original } };
        GameHooks::HookSet s_Hooks(s_Sites);

        Check(!s_Hooks.Prepare(s_Empty.data(), &s_Error) && Contains(s_Error, "test function"), "an address that was not found cannot be hooked");
        Check(!s_Hooks.IsPrepared() && !s_Hooks.Enable(&s_Error), "nothing can be enabled afterwards");
    }

    void TestPlatform() {
        Check(GamePlatform::Detect() == GamePlatform::Id::Unknown, "a program without a launcher's library belongs to none");
    }

    void TestVtableHook() {
        void* s_Vtable[3] = { reinterpret_cast<void*>(1), reinterpret_cast<void*>(2), reinterpret_cast<void*>(3) };
        void* s_Original = nullptr;
        const VtableHook::Slot s_Slots[] = { { 1, reinterpret_cast<void*>(9), &s_Original } };

        Check(VtableHook::Install(s_Vtable, s_Slots), "a vtable can be hooked");
        Check(s_Vtable[1] == reinterpret_cast<void*>(9) && s_Original == reinterpret_cast<void*>(2), "the slot is replaced and the original kept");
        Check(s_Vtable[0] == reinterpret_cast<void*>(1) && s_Vtable[2] == reinterpret_cast<void*>(3), "other slots stay");

        VtableHook::Remove(s_Vtable, s_Slots);
        Check(s_Vtable[1] == reinterpret_cast<void*>(2), "removing restores the original");
        Check(s_Original == reinterpret_cast<void*>(2), "which stays valid for detours still running");
    }
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);

    TestKeyNames();
    TestPressDetector();
    TestCapture();
    TestLog();
    TestPattern();
    TestAddresses();
    TestPlatform();
    TestVtableHook();

    return Finish();
}
