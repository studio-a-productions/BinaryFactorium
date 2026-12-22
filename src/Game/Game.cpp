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
    using Engine::FileSystem;

    constexpr char SettingsFileName[]           = "/binf/settings.bin";
    constexpr u32 SettingsVersion               = 0x01U;
    constexpr Engine::screen_pos StartButtonX   = 25;
    constexpr Engine::screen_pos StartButtonY   = 100;
    constexpr Engine::screen_pos ConfButtonX    = StartButtonX;
    constexpr Engine::screen_pos ConfButtonY    = StartButtonY + 5 + 40;

    constexpr Engine::Time TargetMS             = 24;

    constexpr u32 JoystickSense = 000;

    const char* MMMsgText = "[BEWARE] \nLoading a world might delete the old one.\n\nPress [A] to continue; [B] for back; [X] for definite new world";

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

    Engine::FileHandle* settingsf = &Engine::InvalidFile;

    struct Settings {
        Seed worldseed;
    };

    // TODO: create GameState struct to hold the game state instead cuz this is not good!

    static bool Running = true;
    static GameMode currentMode = GameMode::Start;
    static LoadTarget currentTarget = LoadTarget::Start;
    static Settings settings;
    static bool settingsLoadedCorrectly = false;
    static bool newSeedRequested = false;

    void Start() {
        Engine::Init();
        Logger.Info("I init!!!");

        currentMode = GameMode::Loading;
        currentTarget = LoadTarget::Start;
    }

    static void DisplayMainStart(MainMenu& cur) {
        using Engine::JoystickX;
        using Engine::JoystickY;

        static u8 buttonselect = 0;
        static bool HasSwitched = true;

        if (JoystickY() != 0 && !HasSwitched) {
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

    static void DisplayMainLoadingMsg(MainMenu& cur) {
        RenderText(MMMsgText, 10, 80);

        if (Engine::ButtonPressed(Engine::KEY_A)) {
            cur = MainMenu::Start;
            currentMode = GameMode::Loading;
            currentTarget = LoadTarget::Game;
            newSeedRequested = false;
        } else if (Engine::ButtonPressed(Engine::KEY_B))
            cur = MainMenu::Start;
        else if (Engine::ButtonPressed(Engine::KEY_X)) {
            cur = MainMenu::Start;
            currentMode = GameMode::Loading;
            currentTarget = LoadTarget::Game;
            newSeedRequested = true;
        }
    }

    static inline void DisplayMain() {
        static MainMenu menu = MainMenu::Start;
        
        Engine::DrawSprite(0, 0, TitleScreen, Engine::screen_x, Engine::screen_y);

        switch (menu) {
            case MainMenu::Start:
                DisplayMainStart(menu);
                break;
            case MainMenu::Warning:
                DisplayMainLoadingMsg(menu);
                break;

            default:
                Logger.Error("(Game) Menu not found!");
                menu = MainMenu::Start;
                break;

        }

    }
    
    static void DisplayFileSystemWarning() {
        Engine::ClearFrame();
        RenderText("BEWARE! \n\nOn embedded systems, the game may reformat the SD card, proceed with [A]", 10, 10);
        if (Engine::ButtonPressed(Engine::KEY_A)) {
            currentMode = GameMode::Start;

            if (FileSystem.State() == Engine::FSState::Good) {
                if (FileSystem.FileExists(SettingsFileName)) {
                    settingsf = &FileSystem.GetFile(SettingsFileName);
                    u32 version = 0U;
                    if (settingsf->IsValid()) {
                        settingsf->Read(&version, sizeof(u32), 0U);
                        if (version != SettingsVersion) {
                            Logger.Error("Settings version does not match!");
                            version = SettingsVersion;
                            settingsLoadedCorrectly = false;
                            settingsf->Delete();
                            Engine::Delete(settingsf);
                            settingsf = &FileSystem.CreateFile(SettingsFileName, sizeof(u32) + sizeof(Settings));
                            if (!settingsf->IsValid()) return;
                            settingsf->Write(&version, sizeof(u32));
                        } else {
                            settingsf->Read(&settings, sizeof(Settings), sizeof(u32));
                            settingsLoadedCorrectly = true;
                        }
                    } else Logger.Error("(Game) Couldn't read settingsf");
                } else {
                    settingsLoadedCorrectly = false;
                    Logger.Info("(Game) Creating settingsf...");
                    settingsf = &FileSystem.CreateFile(SettingsFileName, sizeof(u32) + sizeof(Settings));
                    const u32 version = SettingsVersion;
                    if (!settingsf->IsValid()) Logger.Error("(Game) Couldn't create settingsf");
                    else settingsf->Write(&version, sizeof(u32));
                }
            } else Logger.Crit("FileSystem state bad!");
        }
    }
    static void LoadGame() {
        const bool shouldGenNew = newSeedRequested || !settingsLoadedCorrectly;
        if (shouldGenNew) 
            DeleteWorld();
        else Logger.Info("Didn't destroy old caches (probably)");
        Seed worldSeed = shouldGenNew ? Engine::Random() : settings.worldseed;
        SetSeed(worldSeed);
        settings.worldseed = worldSeed;

        InitWorld();

        if (settingsf->IsValid())
            settingsf->Write(&settings, sizeof(Settings), sizeof(u32));

        currentMode = GameMode::Play;
    }
    static void DisplayLoading() {
        switch (currentTarget) {
            case LoadTarget::Start:
                DisplayFileSystemWarning();
                break;
            case LoadTarget::Game:
                LoadGame();
                break;
            default:
                currentTarget = LoadTarget::Game;
                break;
        }
    }

    static void DisplayGame() {
        if (Engine::ButtonPressed(Engine::KEY_START)) {
            SaveWorld();
            DestroyWorld();
            currentMode = GameMode::Start;
            return;
        }

        s32 multipli = Engine::ButtonDown(Engine::KEY_A) ? 4 : 1;
        Camera.Move(Engine::JoystickX()/8190*multipli, -(Engine::JoystickY()/8190)*multipli);
        UpdateWorld();
        RenderWorld();

        Engine::DrawSprite(Engine::screen_x/2-Engine::JoystickX()/7900, Engine::screen_y/2+Engine::JoystickY()/7900, Player[0][0], 16);

        //Logger.Info("X %d.%d Y %d.%d",Camera.x, Camera.cx, Camera.y, Camera.cy);
    }
    void Update() {
        constexpr f32 msAlpha = 0.05F;
        static f32 avrgMs = 0.0F;

        Engine::Update();

        switch (currentMode) {
            case GameMode::Start:
                DisplayMain();
                break;
            case GameMode::Play:
                DisplayGame();
                break;
            case GameMode::Loading:
                DisplayLoading();
                break;
            default: break;
        }

        char buf[10];
        f32 frameMs = static_cast<f32>(Engine::DeltaTime());
        avrgMs = (avrgMs == 0.0F) ? frameMs : (msAlpha * frameMs + (1.0F - msAlpha) * avrgMs);
        Engine::Snprintf(buf, sizeof(buf), "ms: %.1f", avrgMs);

        RenderText(buf, 0, 0);
        Engine::PushFrame();

        if (Engine::DeltaTime() < TargetMS) Engine::Wait(TargetMS-Engine::DeltaTime()-1U);

    }

    void End() {
        if (currentMode == GameMode::Play) {
            SaveWorld();
            DestroyWorld();
        }

        if (settingsf->IsValid())
            Engine::Delete(settingsf);

        Engine::Exit();
    }

}
