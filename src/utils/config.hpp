#pragma once
#include <filesystem>
#include <optional>
#include <string>

struct Settings
{
    struct _Window
    {
        unsigned int Height = 500;
        unsigned int Width = 600;
        unsigned int FPS = 144;
        // Where to put the window; unset = centred on the screen
        std::optional<int> PositionX;
        std::optional<int> PositionY;
        float UiScale = 0.f;  // text and HUD size; 0 = from the window height
        std::string Title = "ATCOS Game";
    } Window;
    struct _Game
    {
        // Simulated seconds per real second (1 = real time)
        float TimeScale = 15.f;
        // ICAO code of a real airport to play at; empty = the built-in aerodrome
        std::string Airport;
    } Game;
    struct _Live
    {
        std::string Provider = "adsb.lol";  // or "adsb.fi", "opensky"
        // Centre on this airport (and draw its runways); empty = use Name/Latitude/Longitude
        std::string Airport = "EGLL";
        std::string Name = "EGLL";          // label for the centre point
        double Latitude = 51.4706;
        double Longitude = -0.4619;
        float RadiusNM = 40.f;
        float PollSeconds = 5.f;
        // OpenSky API client (optional; anonymous access without). Put these in
        // GameConfiguration.local.toml, never in the tracked file.
        std::string OpenSkyClientId;
        std::string OpenSkyClientSecret;
    } Live;
};

class AppConfig
{
   private:
    Settings mSettings;

   public:
    // Keys present in the file override the current settings, so files can be layered.
    // A parse error is logged, not fatal.
    void parseFile(const std::filesystem::path&);

    Settings& GetSettings();
};
