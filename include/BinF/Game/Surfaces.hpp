/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#pragma once

#include "Assets/Surf48x32.hpp"
#include "Assets/Surf64x48.hpp"
#include "Assets/Surf64x64.hpp"

#include <BinF/Engine.hpp>

namespace BinF::Game {

    enum class Surface : u8 {
        W48H32,
        W64H48,
        W64H64
    };

    void DrawSurface(Surface surface, Engine::screen_pos x, Engine::screen_pos y, bool sel = false);
    void DrawSurfaceWithText(const char* txt, Surface surface, Engine::screen_pos x, Engine::screen_pos y, bool sel = false, u16 offset = 0U);
}