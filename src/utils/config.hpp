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
        // "Endless" (no game over, mistakes cost points) or "Challenge" (three strikes)
        std::string Mode = "Endless";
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
    // The start menu's last choice, saved by SaveMenu (defaults: the settings above)
    struct _Menu
    {
        int Item = 0;
        std::string Airport;    // Play at airport
        std::string Recording;  // replay file
        std::string Provider;   // live feed
        float TimeScale = 0.f;  // Play / Play at airport
        std::string Mode;       // as [Game] Mode
        // The game's settings page
        std::string Traffic = "Normal";  // Light, Normal, Busy
        std::string Trails = "Short";    // Off, Short, Long
        std::string Vectors = "1 min";   // speed vectors: Off, 1 min, 2 min, 3 min
        std::string Rings = "On";        // range rings: On, Off
        std::string Labels = "Medium";   // data block size: Small, Medium, Large
        std::string Sound = "Medium";    // volume: Off, Low, Medium, High
        std::string Realism = "Standard";  // or "Realistic": see Simulation::SetRealistic
        std::string Map = "Normal";        // map brightness: Dim, Normal, Bright
    } Menu;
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
    // Writes only the [Menu] table, so the file can be layered over the others
    void SaveMenu(const std::filesystem::path&) const;
};
