// Copyright (C) 2026 NLS-04. Part of MirrorMod, see NOTICE for the additional attribution term.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/CodePattern.h"

#include <windows.h>

#include <algorithm>
#include <cstring>

bool CodePattern::MatchesUnguarded(const uint8_t* p_Code, size_t p_Size) const {
    for (size_t i = 0; i < p_Size; ++i) {
        if (m_Literal[i] && p_Code[i] != m_Bytes[i]) {
            return false;
        }
    }

    return true;
}

bool CodePattern::Matches(const uint8_t* p_Code, size_t p_Size) const {
    __try {
        return MatchesUnguarded(p_Code, std::min(p_Size, m_Size));
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int CodePattern::Find(const uint8_t* p_Begin, size_t p_Size, const uint8_t** p_First) const {
    if (p_Size < m_Size) {
        return 0;
    }

    // Boyer-Moore-Horspool on the longest run: the byte under the run's end says how far the run can move at least.
    const uint8_t* s_Run = m_Bytes + m_RunBegin;
    const size_t s_Last = m_RunSize - 1;
    size_t s_Skip[256];

    std::fill_n(s_Skip, 256, m_RunSize);

    for (size_t i = 0; i < s_Last; ++i) {
        s_Skip[s_Run[i]] = s_Last - i;
    }

    int s_Count = 0;

    __try {
        for (size_t s_Start = 0; s_Start <= p_Size - m_Size;) {
            const uint8_t* s_Code = p_Begin + s_Start;
            const uint8_t s_End = s_Code[m_RunBegin + s_Last];

            if (s_End == s_Run[s_Last] && memcmp(s_Code + m_RunBegin, s_Run, s_Last) == 0 && MatchesUnguarded(s_Code, m_Size)) {
                if (s_Count == 1) {
                    return 2;
                }

                *p_First = s_Code;
                s_Count = 1;
            }

            s_Start += s_Skip[s_End];
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        // What was not searched could hold another match, so the one found so far does not count.
        return 0;
    }

    return s_Count;
}
