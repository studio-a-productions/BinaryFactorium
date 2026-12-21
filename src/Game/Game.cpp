/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#include <BinF/Engine.hpp>
#include <BinF/Game.hpp>
#include <BinF/Game/Font.hpp>
#include <BinF/Game/World.hpp>
#include <BinF/Game/WorldGen.hpp>
#include <BinF/Game/Camera.hpp>

#include <BinF/Game/Assets/TitleScreen.hpp>
#include <BinF/Game/Assets/Player.hpp>
#include <BinF/Game/Assets/StartButton.hpp>
#include <BinF/Game/Assets/ConfButton.hpp>
#include <BinF/Game/Surfaces.hpp>

namespace BinF::Game {
    constexpr char SettingsFileName[]           = "/binf/settings.bin";
    constexpr Engine::screen_pos StartButtonX   = 10;
    constexpr Engine::screen_pos StartButtonY   = 35;
    constexpr Engine::screen_pos ConfButtonX    = 10;
    constexpr Engine::screen_pos ConfButtonY    = StartButtonY + 5 + 40;

    constexpr Engine::Time TargetMS             = 24;

    constexpr u32 JoystickSense = 000;

    const char* MMWarnText = "[BEWARE] Loading a world will delete the old one.\nIf on embedded device, it may reformat the SD!\n\nPress [A] to continue; [B] for back";

    enum class GameMode : u8 {
        Start,
        Pause,
        Play,
        Loading,
        FAILURE = u8m /* death screen time!!! */,
    };

    enum class LoadTarget : u8 {
        Start,
        Game,
        Transition,
        Chunk /* loading a chunk took too long, and thus the player in edge cases gets a load screen */
    };

    enum class MainMenu : u8 { Start, Warning, Config, Error };

    static bool Running = true;
    static GameMode currentMode = GameMode::Start;

    void Start() {
        Engine::Init();
        if (Engine::FileSystem.State() != Engine::FSState::Bad)
        if (Engine::FileSystem.FileExists(SettingsFileName)) {
            auto& settingsfile = Engine::FileSystem.GetFile(SettingsFileName);
            if (!settingsfile.IsValid()) return;
            Engine::Delete<Engine::FileHandle>(&settingsfile);
        }
        SetSeed(Engine::Random());
        Logger.Info("I init!!!");
    }

    static void DisplayMainStart(MainMenu& cur) {
        using Engine::JoystickX;
        using Engine::JoystickY;

        static u8 buttonselect = 0;
        static bool HasSwitched = true;

        if (JoystickY() != 0) {
            if (JoystickY() > 0 && buttonselect) {
                buttonselect--;
                HasSwitched = true;
            } else if (JoystickY() < 0 && buttonselect != 1) {
                buttonselect++;
                HasSwitched = true;
            }
        } else HasSwitched = false;
        
        switch (buttonselect) {
            case 0:
                Engine::DrawSprite(StartButtonX, StartButtonY, StartButton[1][0], StartButtonSizes[0], StartButtonSizes[1]);
                Engine::DrawSprite(ConfButtonX, ConfButtonY, ConfButton[0][0], ConfButtonSizes[0], ConfButtonSizes[1]);
                if (Engine::ButtonPressed(Engine::KEY_A))
                    cur = MainMenu::Warning;
                break;
            case 1:
                Engine::DrawSprite(StartButtonX, StartButtonY, StartButton[0][0], StartButtonSizes[0], StartButtonSizes[1]);
                Engine::DrawSprite(ConfButtonX, ConfButtonY, ConfButton[1][0], ConfButtonSizes[0], ConfButtonSizes[1]);
                if (Engine::ButtonPressed(Engine::KEY_A))
                    cur = MainMenu::Config;
                break;
            default: break;
        }

        
    }

    static void DisplayMainLoadingWarn(MainMenu& cur) {
        RenderText(MMWarnText, 10, 80);

        if (Engine::ButtonPressed(Engine::KEY_A)) {
            cur = MainMenu::Start;
            currentMode = GameMode::Play;
        } else if (Engine::ButtonPressed(Engine::KEY_B))
            cur = MainMenu::Start;
    }

    static inline void DisplayMain() {
        static MainMenu menu = MainMenu::Start;
        
        Engine::DrawSprite(0, 0, TitleScreen, Engine::screen_x, Engine::screen_y);

        switch (menu) {
            case MainMenu::Start:
                DisplayMainStart(menu);
                break;
            case MainMenu::Warning:
                DisplayMainLoadingWarn(menu);
                break;

            default:
                Logger.Error("(Game) Menu not found!");
                menu = MainMenu::Start;
                break;

        }

    }

    static inline void DisplayGame() {
        if (Engine::ButtonPressed(Engine::KEY_B)) {
            Camera.SetPosition(0, 0, 0, 0);
            SetSeed(Engine::Random());
            RegenWorld();
        }
        s32 multipli = Engine::ButtonDown(Engine::KEY_A) ? 4 : 1;
        Camera.Move(Engine::JoystickX()/8190*multipli, -(Engine::JoystickY()/8190)*multipli);
        UpdateWorld();
        RenderWorld();

        Engine::DrawSprite(Engine::screen_x/2-Engine::JoystickX()/7900, Engine::screen_y/2+Engine::JoystickY()/7900, Player[0][0], 16);

        Logger.Info("X %d.%d Y %d.%d",Camera.x, Camera.cx, Camera.y, Camera.cy);
    }
    void Update() {
        Engine::Update();

        switch (currentMode) {
            case GameMode::Start:
                DisplayMain();
                break;
            case GameMode::Play:
                DisplayGame();
                break;
            default: break;
        }

        Engine::PushFrame();
        
        if (Engine::DeltaTime() < TargetMS) Engine::Wait(TargetMS-Engine::DeltaTime());

    }

    void End() {
        Engine::Exit();
    }

}
