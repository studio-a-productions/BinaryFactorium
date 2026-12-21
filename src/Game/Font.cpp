/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#include <BinF/Game/Font.hpp>

namespace BinF::Game {

    constexpr Engine::screen_pos ySpacing = 1;

    using Engine::screen_pos;

    static inline void ToUppercase(char* txt) {
        while (*txt != '\0') {
            if (*txt >= 'a' && *txt <= 'z') 
                *txt = static_cast<char>(*txt - ('a' - 'A'));
            
            txt++;
        }
    }

    static inline s16 GetGlyphIndex(char c) {
        constexpr u16 charCount = sizeof(FontSupportedChars) / sizeof(FontSupportedChars[0]) - 1;

        for (u16 i = 0U; i < charCount; i++) {
            if (FontSupportedChars[i] == c)
                return static_cast<s16>(i);
        }

        return -1;
    }

    static inline void DrawGlyph(s16 indx, screen_pos x, screen_pos y, screen_pos sy, screen_pos my) {
        const screen_pos glyphBottom = y + FontHeight;

        const screen_pos clipTop = (y < sy) ? sy : y;
        const screen_pos clipBottom = (glyphBottom > my) ? my : glyphBottom;

        if (clipTop >= clipBottom) return;

        const screen_pos rowOffset = clipTop - y;
        const screen_pos visibleHeight = clipBottom - clipTop;

        const Engine::colourID* glyph = &FontGlyphs[indx < 0 ? 0 : indx][0][0] + rowOffset * FontWidth;

        Engine::DrawSprite(x, clipTop, glyph, FontWidth, visibleHeight);
    }

    void RenderText(const char* txt, Engine::screen_pos sx, Engine::screen_pos sy, Engine::screen_pos mx, Engine::screen_pos my, Engine::screen_pos yoffset) {
        if (!txt || sx >= mx || sy >= my) return;

        const screen_pos areaWidth = mx - sx;
        if (areaWidth < FontWidth) return;

        char buffer[MaxTextLength + 1];
        u16 length = 0;

        while (length < MaxTextLength && txt[length] != '\0') {
            buffer[length] = txt[length];
            length++;
        }

        buffer[length] = '\0';

        ToUppercase(buffer);
        
        constexpr screen_pos lineHeight = FontHeight + ySpacing;

        screen_pos cursorX = sx;
        screen_pos cursorY = sy - yoffset;

        u16 pos = 0;

        while (pos < length) {
            const char c = buffer[pos];

            switch (c) {
                case '\r':
                    pos++;
                    continue;
                case '\n':
                    cursorX = sx;
                    cursorY += lineHeight;
                    pos++;
                    continue;
                case ' ':
                case '\t': {
                    const screen_pos spaces = (c == '\t') ? 4 : 1;

                    for (screen_pos i = 0; i < spaces; i++)
                        if (cursorX + FontWidth > mx) {
                            cursorX = sx;
                            cursorY += lineHeight;
                        } else cursorX += FontWidth;
                    pos++;
                    continue;
                   }
                default:
                    // first find the end of cur word
                    u16 wordEnd = pos;
                    while (wordEnd < length && buffer[wordEnd] != ' ' && buffer[wordEnd] != '\t' && buffer[wordEnd] != '\n' && buffer[wordEnd] != '\r') 
                        wordEnd++;
                    
                    const screen_pos wordWidth = (wordEnd - pos) * FontWidth;

                    // move entire word when possible
                    if (cursorX != sx && cursorX + wordWidth > mx) {
                        cursorX = sx;
                        cursorY += lineHeight;
                    }

                    // render word, breaking when needed
                    while (pos < wordEnd) {
                        if (cursorX + FontWidth > mx) {
                            cursorX = sx;
                            cursorY += lineHeight;
                        }
                        const s16 glyphIndx = GetGlyphIndex(buffer[pos]);

                        DrawGlyph(glyphIndx, cursorX, cursorY, sy, my);

                        cursorX += FontWidth;
                        pos++;
                    }
                    continue;
            }
        }

    }
}