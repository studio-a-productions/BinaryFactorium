/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#pragma once

#include "common.hpp"
#include "Platform.hpp"

#if BINF_PLATFORM == DESKTOP_SDL
#include <SDL3/SDL_stdinc.h>
#endif

namespace BinF::Engine {
    template <typename... Args>
    inline s32 Snprintf(char* txt, u32 mxl, const char*fmt,  Args&&... args) {
        
        return
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        snprintf(txt, mxl, fmt, std::forward<Args>(args)...);
        #elif BINF_PLATFORM == DESKTOP_SDL
        SDL_snprintf(txt, mxl, fmt, std::forward<Args>(args)...);
        #else
        0;
        #error NOT IMPL
        #endif
    }

    inline void Memset(void* out, u8 a, u16 n) {
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        memset(out, a, n);
        #elif BINF_PLATFORM == DESKTOP_SDL
        SDL_memset(out, a, n);
        #endif
    }
}