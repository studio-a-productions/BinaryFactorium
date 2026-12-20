/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#pragma once

#include <BinF/Types.hpp>
#include <BinF/Engine.hpp>

#include "Assets/FontGlyphs.hpp"

namespace BinF::Game {
    /*
        Notes:
            All letters are uppercase, no variants exist
            The '&' is translated into the math logical and instead, but is basically the same thing
    */
    const char FontSupportedChars[] = {
        ' ',
        'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 
        '0', '1', '2', '3', '4', '5', '6', '7', '8', '9',
        '.', ',', '!', ';', '\'', '\"', '-', '_', '(', ')', '[', ']', '*', '%', '#', '$' /* € */, '&'
    };

    const char LowercaseLetters[] = {
        "abcdefghijklmnopqrstuvwxyz"
    };

    constexpr u8 FontHeight = 8U;
    constexpr u8 FontWidth  = 6U;

    constexpr u16 MaxTextLength = 234U;

    void RenderText(const char*, Engine::screen_pos sx, Engine::screen_pos sy, Engine::screen_pos mx = Engine::screen_x, Engine::screen_pos my = Engine::screen_y, Engine::screen_pos yoffset = 0);

}