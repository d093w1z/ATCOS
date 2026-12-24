#include "config.hpp"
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
    mSettings.Window.Title = tbl["Window"]["Title"].value_or("ATCOS Game");
    mSettings.Window.Height = tbl["Window"]["Height"].value_or(500u);
    mSettings.Window.Width = tbl["Window"]["Width"].value_or(600u);
    mSettings.Window.FPS = tbl["Window"]["FPS"].value_or(144u);

    mSettings.Window.PositionX = tbl["Window"]["PositionX"].value_or(0);
    mSettings.Window.PositionY = tbl["Window"]["PositionY"].value_or(0);

    mSettings.Game.TimeScale = tbl["Game"]["TimeScale"].value_or(mSettings.Game.TimeScale);
}
