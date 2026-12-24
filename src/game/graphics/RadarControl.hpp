#pragma once
#include <map>
#include <memory>
#include <optional>

#include "AircraftShape.hpp"
#include "AirspaceShape.hpp"
#include "CommandInput.hpp"
#include "GameOverlay.hpp"
#include "RadarBackground.hpp"
#include "RenderEngine.hpp"
#include "ScreenTransform.hpp"
#include "core/simulation.hpp"

// The radar scope: turns player input into simulation commands and simulation state into
// drawables. All game rules live in Simulation.
class RadarControl
{
   public:
    RadarControl();

    void AddRenderEngine(std::shared_ptr<RenderEngine> re);
    // Lay out the scope for the window and start a new game, at a real airport if given
    // (its runways, and gates generated for the sector) or else the built-in aerodrome
    void Start(sf::Vector2u windowSize, float timeScale,
               const std::optional<AirportRecord>& airport = std::nullopt);

    void Update(float dt);
    void HandleInputs(const std::optional<sf::Event>& event, const sf::RenderWindow& window);
    // Continuous (held-key) controls; call once per frame while the window has focus
    void UpdateHeldKeys(float dt);

    [[nodiscard]] bool IsGameOver() const;
    void Reset();

   private:
    Simulation mSim;
    ScreenTransform mTransform;
    sf::Vector2f mWindowSize;
    std::map<SquawkCode, std::shared_ptr<AircraftShape>> mShapes;
    std::optional<SquawkCode> mSelected;

    std::shared_ptr<RenderEngine> mRenderEngine;
    std::shared_ptr<CommandInput> mCommandInput;
    std::shared_ptr<GameOverlay> mGameOverlay;
    std::shared_ptr<RadarBackground> mRadarBackground;
    std::shared_ptr<AirspaceShape> mAirspaceShape;

    // Heading drag state (click-drag from an aircraft to point it)
    bool mDragging = false;
    bool mSwallowRestartChar = false;
    sf::Vector2f mDragScreenPos;
    std::shared_ptr<sf::VertexArray> mHeadingDragLine;

    // Predictive path trace for the selected aircraft
    std::shared_ptr<sf::VertexArray> mPredictivePath;

    [[nodiscard]] Aircraft* Selected();
    void Deselect();
    void SyncShapes();
    void RebuildScope();  // static layers, after a zoom
    void DrawPredictivePath(const Aircraft& aircraft);
};
