#include "config.hpp"
#include <fstream>
#include <string>
#include <toml++/toml.hpp>
#include "log.hpp"

Settings& AppConfig::GetSettings()
{
    return mSettings;
}

void AppConfig::parseFile(const std::filesystem::path& filePath)
{
    toml::table tbl;
    try
    {
        tbl = toml::parse_file(filePath.string());
        ATCOS_LIB_INFO("Configuration loaded: {}", filePath.string());
    }
    catch (const toml::parse_error& err)
    {
        ATCOS_LIB_ERROR("Error parsing '{}', using defaults:\n{}\n--> line {}, column {}",
                        filePath.string(), err.description(), err.source().begin.line,
                        err.source().begin.column);
    }
    auto& w = mSettings.Window;
    w.Title = tbl["Window"]["Title"].value_or(w.Title);
    w.Height = tbl["Window"]["Height"].value_or(w.Height);
    w.Width = tbl["Window"]["Width"].value_or(w.Width);
    w.FPS = tbl["Window"]["FPS"].value_or(w.FPS);
    if (auto x = tbl["Window"]["PositionX"].value<int>()) w.PositionX = x;
    if (auto y = tbl["Window"]["PositionY"].value<int>()) w.PositionY = y;
    w.UiScale = tbl["Window"]["UiScale"].value_or(w.UiScale);

    mSettings.Game.TimeScale = tbl["Game"]["TimeScale"].value_or(mSettings.Game.TimeScale);
    mSettings.Game.Airport = tbl["Game"]["Airport"].value_or(mSettings.Game.Airport);
    mSettings.Game.Mode = tbl["Game"]["Mode"].value_or(mSettings.Game.Mode);

    auto& live = mSettings.Live;
    live.Provider = tbl["Live"]["Provider"].value_or(live.Provider);
    live.Airport = tbl["Live"]["Airport"].value_or(live.Airport);
    live.Name = tbl["Live"]["Name"].value_or(live.Name);
    live.Latitude = tbl["Live"]["Latitude"].value_or(live.Latitude);
    live.Longitude = tbl["Live"]["Longitude"].value_or(live.Longitude);
    live.RadiusNM = tbl["Live"]["RadiusNM"].value_or(live.RadiusNM);
    live.PollSeconds = tbl["Live"]["PollSeconds"].value_or(live.PollSeconds);
    live.OpenSkyClientId = tbl["Live"]["OpenSkyClientId"].value_or(live.OpenSkyClientId);
    live.OpenSkyClientSecret =
        tbl["Live"]["OpenSkyClientSecret"].value_or(live.OpenSkyClientSecret);

    auto& menu = mSettings.Menu;
    menu.Item = tbl["Menu"]["Item"].value_or(menu.Item);
    menu.Airport = tbl["Menu"]["Airport"].value_or(menu.Airport);
    menu.Recording = tbl["Menu"]["Recording"].value_or(menu.Recording);
    menu.Provider = tbl["Menu"]["Provider"].value_or(menu.Provider);
    menu.TimeScale = tbl["Menu"]["TimeScale"].value_or(menu.TimeScale);
    menu.Mode = tbl["Menu"]["Mode"].value_or(menu.Mode);
    menu.Traffic = tbl["Menu"]["Traffic"].value_or(menu.Traffic);
    menu.Trails = tbl["Menu"]["Trails"].value_or(menu.Trails);
    menu.Vectors = tbl["Menu"]["Vectors"].value_or(menu.Vectors);
    menu.Rings = tbl["Menu"]["Rings"].value_or(menu.Rings);
    menu.Labels = tbl["Menu"]["Labels"].value_or(menu.Labels);
    menu.Sound = tbl["Menu"]["Sound"].value_or(menu.Sound);
    menu.Realism = tbl["Menu"]["Realism"].value_or(menu.Realism);
    menu.Map = tbl["Menu"]["Map"].value_or(menu.Map);
}

void AppConfig::SaveMenu(const std::filesystem::path& filePath) const
{
    const auto& menu = mSettings.Menu;
    const toml::table tbl{{"Menu", toml::table{{"Item", menu.Item},
                                               {"Airport", menu.Airport},
                                               {"Recording", menu.Recording},
                                               {"Provider", menu.Provider},
                                               {"TimeScale", menu.TimeScale},
                                               {"Mode", menu.Mode},
                                               {"Traffic", menu.Traffic},
                                               {"Trails", menu.Trails},
                                               {"Vectors", menu.Vectors},
                                               {"Rings", menu.Rings},
                                               {"Labels", menu.Labels},
                                               {"Sound", menu.Sound},
                                               {"Realism", menu.Realism},
                                               {"Map", menu.Map}}}};
    std::ofstream file(filePath);
    file << "# The start menu's last choice, written by ATCOS. Delete it to forget.\n"
         << tbl << "\n";
    if (!file) ATCOS_LIB_WARN("Cannot save the menu choice to '{}'", filePath.string());
}
