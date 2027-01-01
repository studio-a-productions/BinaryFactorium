/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#pragma once

#include <BinF/Types.hpp>

namespace BinF::Game {
    enum class Building : u8 {
        None = 0,
        ConveyorMk1_N,
        ConveyorMk1_E,
        ConveyorMk1_S,
        ConveyorMk1_W,
        ConveyorMk2_N,
        ConveyorMk2_E,
        ConveyorMk2_S,
        ConveyorMk2_W,
        ConveyorMk3_N,
        ConveyorMk3_E,
        ConveyorMk3_S,
        ConveyorMk3_W,

        FabricatorMk1_N,

        MinerMk1_N,

        SmelterMk1_N,
    };

    enum class SubTile : u8 {
        UpLeft, UpRight,
        DownLeft, DownRight
    };

    static inline SubTile MakeSubTile(bool right, bool down) {
        if (!right && !down) return SubTile::UpLeft;
        else if (right && !down) return SubTile::UpRight;
        else if (!right && down) return SubTile::DownLeft;
        else return SubTile::DownRight;
    }
    
    // A number/uid of where its buildings are stored, fetched seperately
    using BuildingMap = u64;

    /// @brief Render's a building, with the SubTile being its leftunder corner
    /// @param b building
    /// @param x chunk in x from the camera's chunk
    /// @param y chunk in y from the camera's chunk
    /// @param indx index in the chunk
    /// @param st sub tile
    void RenderBuilding(Building b, s8 x, s8 y, u8 indx, SubTile st);
};