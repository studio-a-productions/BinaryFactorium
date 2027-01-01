/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#pragma once
#include <BinF/Types.hpp>
#include <BinF/Engine.hpp>
#include <BinF/Game/Chunk.hpp>

#include <limits>

namespace BinF::Game {
    // Chunk Coordinates
    using WorldAxis = s32;
    constexpr s64 WorldAxisMin = (std::numeric_limits<WorldAxis>::min)(), WorldAxisMax = (std::numeric_limits<WorldAxis>::max)();

    void SnapToSubTileGrid(WorldAxis& chunkX, WorldAxis& chunkY, PixelOffset px, PixelOffset py, u8& indx, SubTile& corner);

    // can read from disk ?
    void InitWorld();

    void RegenWorld();

    // moves the world based on Camera
    void UpdateWorld();
    
    // renders locally stored buffer
    void RenderWorld();

    // cleans the world-allocated data
    void DestroyWorld();

    void DeleteWorld();

    bool SaveWorld();
    
}
