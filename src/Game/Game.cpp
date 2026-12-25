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

    constexpr char SettingsFileName[]           = "/settings.bnf";
    constexpr u32 SettingsVersion               = 0x03U;
    constexpr Engine::screen_pos StartButtonX   = 25;
    constexpr Engine::screen_pos StartButtonY   = 100;
    constexpr Engine::screen_pos ConfButtonX    = StartButtonX;
    constexpr Engine::screen_pos ConfButtonY    = StartButtonY + 5 + 40;

    constexpr Engine::Time TargetMS             = 24;

    constexpr u32 JoystickSense = 000;

    const char* MMMsgText = "[BEWARE] \nLoading a world might delete the old one.\n\nPress [A] to continue; [B] for back; [X] for definite new world";

    enum class LoadTarget : u8 {
        Start,
        OldWorld,
        NewWorld,
        Transition,
        Chunk /* loading a chunk took too long, and thus the player in edge cases gets a load screen */
    };

    enum class GameScreen : u8 {
        Menu,
        Game,
        Loading,
        FAILURE = u8m
    };

    enum class MainMenu : u8 { Start, Warning, Config, Worlds, Error };

    struct Settings {
        bool world;
        Seed worldseed;
        WorldAxis camX = 0, camY = 0;
        PixelOffset camCX = 0, camCY = 0;
    };

    // TODO: create GameState struct to hold the game state instead cuz this is not good!

    struct GameState {
        bool running = false;
        bool worldLoaded = false;
        MainMenu menu = MainMenu::Start;
        GameScreen screen = GameScreen::Loading;
        LoadTarget screenTarget = LoadTarget::Start;
        Settings settings;
        Engine::FileHandle* settingsf = &Engine::InvalidFile;
    };

    static GameState state = GameState{};


    static inline void SaveCameraPosition() {
        state.screen = GameScreen::Menu;
        state.settings.camX = Camera.x;
        state.settings.camY = Camera.y;
        state.settings.camCX = Camera.cx;
        state.settings.camCY = Camera.cy;

        if (state.settingsf->IsValid())
            state.settingsf->Write(&state.settings, sizeof(Settings), sizeof(u32));
    }

    static void DumpSettingsContents() {
        Logger.Info("Settings: %d.%d, %d.%d, %u", state.settings.camX, state.settings.camCX, state.settings.camY, state.settings.camCY);
    }


    void Start() {
        Engine::Init();
        Logger.Info("I init!!!");

        state.screen = GameScreen::Loading;
        state.screenTarget = LoadTarget::Start;
    }

    static void DisplayMainStart() {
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
                    state.menu = MainMenu::Worlds;
                break;
            case 1:
                Engine::DrawSprite(StartButtonX, StartButtonY, StartButton[0][0], StartButtonSizes[0], StartButtonSizes[1]);
                Engine::DrawSprite(ConfButtonX, ConfButtonY, ConfButton[1][0], ConfButtonSizes[0], ConfButtonSizes[1]);
                if (Engine::ButtonPressed(Engine::KEY_A))
                    state.menu = MainMenu::Config;
                break;
            default: break;
        }

        
    }

    static void DisplayMainWorlds() {
        using Engine::JoystickY;
        static s16 scroll = 0U;

        if (Engine::ButtonPressed(Engine::KEY_B))
            state.menu = MainMenu::Start;
        else if (Engine::ButtonPressed(Engine::KEY_A)) {
            if (state.settings.world)
                state.menu = MainMenu::Warning;
            else {
                state.screen = GameScreen::Loading;
                state.screenTarget = LoadTarget::NewWorld;
            }
        }
        if (state.settings.world) scroll = 0;
        else scroll -= JoystickY()/static_cast<s16>(u16m/10);

        if (scroll < 0)
            scroll = 0;
        if (scroll > FontHeight * 2) scroll = FontHeight * 2;

        DrawSurfaceWithText(state.settings.world ? "WORLD" : "You have no worlds yet, \npress [A] to create one", Surface::W64H64, (Engine::screen_x-64)/2, (Engine::screen_y-64)/2, state.settings.world, scroll);
    }

    static void DisplayMainLoadingMsg() {
        RenderText(MMMsgText, 10, 80);

        if (Engine::ButtonPressed(Engine::KEY_A)) {
            state.menu = MainMenu::Start;
            state.screen = GameScreen::Loading;
            state.screenTarget = LoadTarget::OldWorld;
        } else if (Engine::ButtonPressed(Engine::KEY_B))
            state.menu = MainMenu::Start;
        else if (Engine::ButtonPressed(Engine::KEY_X)) {
            state.menu = MainMenu::Start;
            state.screen = GameScreen::Loading;
            state.screenTarget = LoadTarget::NewWorld;
        }
    }

    static inline void DisplayMain() {
        Engine::DrawSprite(0, 0, TitleScreen, Engine::screen_x, Engine::screen_y);

        switch (state.menu) {
            case MainMenu::Start:
                DisplayMainStart();
                break;
            case MainMenu::Warning:
                DisplayMainLoadingMsg();
                break;
            case MainMenu::Worlds:
                DisplayMainWorlds();
                break;

            default:
                Logger.Error("(Game) Menu not found!");
                state.menu = MainMenu::Start;
                break;
        }

    }
    
    static void DisplayFileSystemWarning() {
        Engine::ClearFrame();
        RenderText("BEWARE! \n\nOn embedded systems, the game may reformat the SD card, proceed with [A]", 10, 10);
        if (Engine::ButtonPressed(Engine::KEY_A)) {
            state.screen = GameScreen::Menu;

            if (FileSystem.State() == Engine::FSState::Good) {
                if (FileSystem.FileExists(SettingsFileName)) {
                    state.settingsf = &FileSystem.GetFile(SettingsFileName);
                    u32 version = 0U;
                    if (state.settingsf->IsValid()) {
                        state.settingsf->Read(&version, sizeof(u32), 0U);
                        if (version != SettingsVersion) {
                            Logger.Error("Settings version does not match!");
                            version = SettingsVersion;
                            state.settings.world = false;
                            state.settingsf->Delete();
                            Engine::Delete(state.settingsf);
                            state.settingsf = &FileSystem.CreateFile(SettingsFileName, sizeof(u32) + sizeof(Settings));
                            if (!state.settingsf->IsValid()) return;
                            state.settingsf->Write(&version, sizeof(u32));
                        } else {
                            Logger.Info("(Game) Reading Settings...");
                            state.settingsf->Read(&state.settings, sizeof(Settings), sizeof(u32));
                            DumpSettingsContents();
                        }
                    } else Logger.Error("(Game) Couldn't read settingsf");
                } else {
                    state.settings.world = false;
                    Logger.Info("(Game) Creating settingsf...");
                    state.settingsf = &FileSystem.CreateFile(SettingsFileName, sizeof(u32) + sizeof(Settings));
                    const u32 version = SettingsVersion;
                    if (!state.settingsf->IsValid()) Logger.Error("(Game) Couldn't create settingsf");
                    else state.settingsf->Write(&version, sizeof(u32));
                }
            } else Logger.Crit("FileSystem state bad!");
        }
    }
    static void LoadGame(bool n) {
        if (!state.worldLoaded) {
            const bool shouldGenNew = n || !state.settings.world;
            if (shouldGenNew) 
                DeleteWorld();
            else Logger.Info("Didn't destroy old caches (probably)");
            Seed worldSeed = shouldGenNew ? Engine::Random() : state.settings.worldseed;
            SetSeed(worldSeed);
            state.settings.worldseed = worldSeed;

            state.worldLoaded = true;
            state.settings.world = true;
            
            InitWorld();

            if (state.settingsf->IsValid())
                state.settingsf->Write(&state.settings, sizeof(Settings), sizeof(u32));
        }
        if (!n) {
            Camera.SetPosition(state.settings.camX, state.settings.camY, state.settings.camCX, state.settings.camCY);
            Logger.Info("(Game) Set Camera's position: %d.%d, %d.%d", Camera.x, Camera.cx, Camera.y, Camera.cy);
        }
        state.screen = GameScreen::Game;
    }
    static void DisplayLoading() {
        switch (state.screenTarget) {
            case LoadTarget::Start:
                DisplayFileSystemWarning();
                break;
            case LoadTarget::NewWorld:
                LoadGame(true);
                break;
            case LoadTarget::OldWorld:
                Logger.Info("(Game) Chosen to keep old world");
                LoadGame(false);
                break;
            default:
                Logger.Error("(Game) Unhandled screenTarget of type %u", (u32)state.screenTarget);
                break;
        }
    }

    static void DisplayGame() {
        if (Engine::ButtonPressed(Engine::KEY_START)) {
            SaveCameraPosition();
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
        Engine::Time last = Engine::GetTime();

        switch (state.screen) {
            case GameScreen::Menu:
                DisplayMain();
                break;
            case GameScreen::Game:
                DisplayGame();
                break;
            case GameScreen::Loading:
                DisplayLoading();
                break;
            default: break;
        }

        char buf[10];
        f32 frameMs = static_cast<f32>(Engine::GetTime() - last);
        avrgMs = (avrgMs == 0.0F) ? frameMs : (msAlpha * frameMs + (1.0F - msAlpha) * avrgMs);
        Engine::Snprintf(buf, sizeof(buf), "ms - %.1f", avrgMs);

        RenderText(buf, 0, 0);
        Engine::PushFrame();

        if (Engine::GetTime() - last < TargetMS) Engine::Wait(TargetMS - (Engine::GetTime() - last));

    }

    void End() {
        if (state.worldLoaded) {
            SaveCameraPosition();
            SaveWorld();
            DestroyWorld();
            state.worldLoaded = false;
        }

        if (state.settingsf->IsValid()) {
            state.settingsf->Write(&state.settings, sizeof(Settings), sizeof(u32));
            if (state.settingsf->ShouldFree())
                Engine::Delete(state.settingsf);
        }

        Engine::Exit();
    }

}
