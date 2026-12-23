#pragma once
#include <memory>
#include <random>

#include "AircraftShape.hpp"
#include "AirspaceShape.hpp"
#include "CommandInput.hpp"
#include "GameOverlay.hpp"
#include "RadarBackground.hpp"
#include "RenderEngine.hpp"
#include "core/conflict_detector.hpp"
#include "core/radar.hpp"
#include "game_session.hpp"

class RadarControl : public Radar
{
   public:
    RadarControl();
    ~RadarControl() = default;

    void AddRenderEngine(std::shared_ptr<RenderEngine> re);
    void SetWindowSize(unsigned int width, unsigned int height);

    void Update(float dt) override;
    void DrawEntities();
    void HandleInputs(const std::optional<sf::Event>& event, const sf::RenderWindow& window);
    // Continuous (held-key) controls; call once per frame while the window has focus
    void UpdateHeldKeys(float dt);

    [[nodiscard]] bool IsGameOver() const;
    void Reset();

   private:
    std::shared_ptr<RenderEngine> mRenderEngine;
    std::shared_ptr<AircraftShape> mSelected;
    std::shared_ptr<CommandInput> mCommandInput;
    std::shared_ptr<GameOverlay> mGameOverlay;
    std::shared_ptr<RadarBackground> mRadarBackground;
    std::shared_ptr<AirspaceShape> mAirspaceShape;

    ConflictDetector mConflictDetector;
    // 1.5× the standard minima — aircraft within this zone get an amber warning.
    // Also the clearance a newly spawned aircraft must have from existing traffic.
    static constexpr SeparationMinima kProximityMinima{67.5f, 15U};
    ConflictDetector mProximityDetector{kProximityMinima};
    GameSession mSession;

    std::mt19937 mRng{std::random_device{}()};
    unsigned int mNextSquawk = 0;
    sf::Vector2f mWindowSize{600.f, 500.f};

    // Heading drag state (Endless ATC-style click-drag control)
    bool mDragging = false;
    bool mSwallowRestartChar = false;
    sf::Vector2f mDragWorldPos;
    std::shared_ptr<sf::VertexArray> mHeadingDragLine;

    // Predictive path trace for selected aircraft
    std::shared_ptr<sf::VertexArray> mPredictivePath;

    void DrawPredictivePath();

    void SpawnAircraft();
};
