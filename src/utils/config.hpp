#pragma once
#include <filesystem>
#include <string>

struct Settings
{
    struct _Window
    {
        unsigned int Height = 0;
        unsigned int Width = 0;
        unsigned int FPS = 0;
        int PositionX = 0;
        int PositionY = 0;
        std::string Title = "";
    } Window;
    struct _Game
    {
        // Simulated seconds per real second (1 = real time)
        float TimeScale = 15.f;
    } Game;
};

class AppConfig
{
   private:
    Settings mSettings;

   public:
    // Missing file or keys fall back to defaults; a parse error is logged, not fatal.
    void parseFile(const std::filesystem::path&);

    Settings& GetSettings();
};
