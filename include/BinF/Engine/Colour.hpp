/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#pragma once

#include "common.hpp"

namespace BinF::Engine {
    using colour = u16;

    constexpr inline colour ToColour(const u8 r, const u8 g, const u8 b) {
        return (colour)(
            ((colour)((r >> 3) & 0x1F) << 11)   |
            ((colour)((g >> 2) & 0x3F) << 5 )   |
            (colour)( (b >> 3) & 0x1F )
        );
    }


    constexpr colour black  = 0x0000;
    constexpr colour blue   = 0x001F;
    constexpr colour green  = 0x07E0;
    constexpr colour red    = 0xF800;
    constexpr colour white  = u16m;

}