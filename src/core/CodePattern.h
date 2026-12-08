// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>

/**
 * Bytes to recognise a piece of the game by, written as "48 8B 0D ? ? ? ? FF 50 68".
 *
 * A question mark stands for any byte. Everything the linker decides has to be one: the distances to other functions and
 * to global data differ between two builds of the same source. The text is checked while compiling.
 */
class CodePattern {
public:
    static constexpr size_t c_MaxSize = 128;

    consteval CodePattern(const char* p_Text) {
        for (const char* s_Char = p_Text; *s_Char != '\0';) {
            if (*s_Char == ' ') {
                ++s_Char;
                continue;
            }

            if (m_Size == c_MaxSize) {
                throw "The pattern is too long";
            }

            if (*s_Char == '?') {
                ++s_Char;
            }
            else {
                m_Bytes[m_Size] = static_cast<uint8_t>(HexDigit(s_Char[0]) * 16 + HexDigit(s_Char[1]));
                m_Literal[m_Size] = true;
                s_Char += 2;
            }

            ++m_Size;
        }

        FindLongestRun();

        if (m_RunSize == 0) {
            throw "The pattern has no bytes to search for";
        }
    }

    size_t GetSize() const { return m_Size; }

    /** Whether the first p_Size bytes of the pattern are found at p_Code. Unreadable memory does not match. */
    bool Matches(const uint8_t* p_Code, size_t p_Size = c_MaxSize) const;

    /** The number of matches, where 2 stands for any higher number too, and the first of them. 0 if memory is unreadable. */
    int Find(const uint8_t* p_Begin, size_t p_Size, const uint8_t** p_First) const;

private:
    static consteval int HexDigit(char p_Char) {
        if (p_Char >= '0' && p_Char <= '9') {
            return p_Char - '0';
        }

        if (p_Char >= 'A' && p_Char <= 'F') {
            return p_Char - 'A' + 10;
        }

        throw "A pattern consists of two digit hexadecimal numbers and question marks";
    }

    consteval void FindLongestRun() {
        size_t s_Begin = 0;

        for (size_t i = 0; i < m_Size; ++i) {
            if (!m_Literal[i]) {
                s_Begin = i + 1;
            }
            else if (i + 1 - s_Begin > m_RunSize) {
                m_RunBegin = s_Begin;
                m_RunSize = i + 1 - s_Begin;
            }
        }
    }

    bool MatchesUnguarded(const uint8_t* p_Code, size_t p_Size) const;

    uint8_t m_Bytes[c_MaxSize] {};
    bool m_Literal[c_MaxSize] {};
    size_t m_Size = 0;

    // The longest part without a question mark, which is what the search looks for first.
    size_t m_RunBegin = 0;
    size_t m_RunSize = 0;
};
