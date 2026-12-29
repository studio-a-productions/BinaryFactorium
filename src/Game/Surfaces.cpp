/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#include <BinF/Game/Surfaces.hpp>
#include <BinF/Game/Font.hpp>

namespace BinF::Game {
    constexpr Engine::screen_pos surfacePadding = 6;

    void DrawSurface(Surface surface, Engine::screen_pos x, Engine::screen_pos y, bool sel) {
        switch (surface) {
            case Surface::W48H32:
                Engine::DrawSprite(x, y, Surf48x32[sel ? 1 : 0][0], Surf48x32Sizes[0], Surf48x32Sizes[1]);
                break;
            case Surface::W64H48:
                Engine::DrawSprite(x, y, Surf64x48[sel ? 1 : 0][0], Surf64x48Sizes[0], Surf64x48Sizes[1]);
                break;
            case Surface::W64H64:
                Engine::DrawSprite(x, y, Surf64x64[sel ? 1 : 0][0], Surf64x64Sizes[0], Surf64x64Sizes[1]);
                break;

            default: 
                Logger.Warn("(Surfaces) Not a surface!");
                return;
        }
    }

    void DrawSurfaceWithText(const char* txt, Surface surface, Engine::screen_pos x, Engine::screen_pos y, bool sel, u16 offset) {
        using Engine::screen_pos;
        if (!txt) return;

        screen_pos txtX     = 0;
        screen_pos txtY     = 0;
        screen_pos txtXEnd  = 0;
        screen_pos txtYEnd  = 0;

        switch (surface) {
            case Surface::W48H32:
                DrawSurface(surface, x, y, sel);
                txtX = x + surfacePadding;
                txtY = y + surfacePadding;

                txtXEnd = txtX - 2*surfacePadding + Surf48x32Sizes[0];
                txtYEnd = txtY - 2*surfacePadding + Surf48x32Sizes[1];
                break;
            case Surface::W64H48:
                DrawSurface(surface, x, y, sel);
                txtX = x + surfacePadding;
                txtY = y + surfacePadding;

                txtXEnd = txtX - 2*surfacePadding + Surf64x48Sizes[0];
                txtYEnd = txtY - 2*surfacePadding + Surf64x48Sizes[1];
                break;
            case Surface::W64H64:
                DrawSurface(surface, x, y, sel);
                txtX = x + surfacePadding;
                txtY = y + surfacePadding;

                txtXEnd = txtX - 2*surfacePadding + Surf64x64Sizes[0];
                txtYEnd = txtY - 2*surfacePadding + Surf64x64Sizes[1];
                break;

            default: 
                return;
        }

        RenderText(txt, txtX, txtY, txtXEnd, txtYEnd, offset);

    }
}