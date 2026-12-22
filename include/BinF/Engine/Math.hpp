/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#pragma once 

#include "common.hpp"

namespace BinF::Engine {
    template<typename T>
    constexpr inline T Clamp(T val, T min, T max) {
        return (val < min ? min : (val > max ? max : val));
    }
    template<typename T>
    constexpr inline T Sqr(T a) {
        return a*a;
    }
    template<typename T>
    constexpr inline T FloorDiv(T a, T b) {
        T q = a / b;
        return ((a % b != 0) && (a < 0)) ? q-1 : q;
    }
    template<typename T>
    constexpr inline T Max(T a, T b) {
        return a > b ? a : b;
    }

    constexpr inline f32 Lerp(const f32 a, const f32 b, const f32 t) {
        return a + (b - a) * t;
    }

    u32 Random();
}