#pragma once
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "AircraftShape.hpp"
#include "AirspaceShape.hpp"
#include "AlertList.hpp"
#include "ClearancePanel.hpp"
#include "CommandInput.hpp"
#include "EventCues.hpp"
#include "GameOverlay.hpp"
#include "GameSidebar.hpp"
#include "RadarBackground.hpp"
#include "RenderEngine.hpp"
#include "ScopeNavigation.hpp"
#include "ScreenTransform.hpp"
#include "SettingsPanel.hpp"
#include "SoundCues.hpp"
#include "core/feed.hpp"
#include "core/simulation.hpp"

// The radar scope: turns player input into simulation commands and simulation state into
// drawables. All game rules live in Simulation.
class RadarControl
{
   public:
    RadarControl();
    ~RadarControl();  // saves the game, if saving is on

    void AddRenderEngine(std::shared_ptr<RenderEngine> re);
    // Lay out the scope for the window and start a new game, at a real airport if given
    // (its runways, and gates generated for the sector) or else the built-in aerodrome.
    // With `seed`, the traffic is real: aircraft join the game as the real ones enter the
    // sector, and the simulation runs at the source's speed instead of `timeScale`.
    void Start(sf::Vector2u windowSize, float timeScale,
               const std::optional<AirportRecord>& airport = std::nullopt,
               std::unique_ptr<TrafficSource> seed = nullptr);
    // After Start; kept across restarts. Challenge unless set
    void SetMode(GameMode mode)
    {
        mSim.SetMode(mode);
    }
    // The settings page's values (traffic, display, mode for the next game, game speed),
    // applied now and changed by the page. Owned by the caller, which saves them.
    void SetOptions(Settings::_Menu* options);
    // Save the game to `path` every minute and when it closes, and delete the file when
    // the game is over. Not for games with real traffic, which can't be resumed.
    void SaveTo(std::string path);
    // After Start: carry on with a game saved by SaveTo (the same airport). False, and
    // the new game stays, if it can't be read.
    [[nodiscard]] bool Resume(std::istream& saved);
    // The airport a saved game was played at ("" = built-in), from its first line
    [[nodiscard]] static std::optional<std::string> SavedAirport(std::istream& saved);
    // After Start (built-in aerodrome): the tutorial instead of a game. One arrival, and
    // a prompt for each step that waits for it, pointing at the control to use.
    void StartTutorial();
    // The window was resized: lay out the HUD again and refit the scope
    void Resize(sf::Vector2u windowSize);
    // A problem the player should know about, shown in red above the command line
    void ShowError(const std::string& message);

    void Update(float dt);
    void HandleInputs(const std::optional<sf::Event>& event, const sf::RenderWindow& window);

    [[nodiscard]] bool IsGameOver() const;
    void Reset();
    // Esc on the game-over screen: back to the start menu
    [[nodiscard]] bool WantsMenu() const
    {
        return mWantsMenu;
    }

   private:
    Simulation mSim;
    ScreenTransform mTransform;
    ScopeNavigation mNavigation;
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
    sf::Vector2f mMouse{-1e6f, -1e6f};  // last mouse position: the block under it opens up
    std::shared_ptr<sf::VertexArray> mHeadingDragLine;
    std::shared_ptr<sf::Text> mDragLabel;  // what the drag will clear it for
    // Pointing the selected aircraft at a spot (a drag from it, a right-click): direct to
    // a fix the spot is close to, else the heading there
    struct Pointing
    {
        std::optional<std::string> fix;
        sf::Vector2f at;  // screen: the fix, or the spot
        int heading = 0;  // 0-359
    };
    // Nothing when the spot is too close to the aircraft to mean a direction
    [[nodiscard]] std::optional<Pointing> PointingAt(const Aircraft& aircraft,
                                                     sf::Vector2f screen) const;
    void PointTo(const Pointing& pointing);  // clears it at once, with anything set up

    // Data block drag: which aircraft, where in the block it was grabbed, and whether
    // the mouse has moved enough to count (else it was a click)
    struct BlockDrag
    {
        SquawkCode aircraft;
        sf::Vector2f grab;
        sf::Vector2f from;
        bool moved = false;
        std::optional<AircraftShape::Field> field;  // a value pressed: typed, if not dragged
    };
    std::optional<BlockDrag> mBlockDrag;

    // Range/bearing lines (Ctrl+drag). An end on an aircraft follows it; `point` is
    // where it is (or was last, once the aircraft has gone)
    struct RangeEnd
    {
        std::optional<SquawkCode> aircraft;
        Vec2 point;
    };
    struct RangeLine
    {
        RangeEnd from, to;
    };
    std::vector<RangeLine> mRangeLines;
    std::optional<RangeLine> mRangeDraft;  // being drawn
    std::shared_ptr<sf::VertexArray> mRangeVerts;
    std::vector<std::shared_ptr<sf::Text>> mRangeLabels;
    // The selected aircraft's route ahead, and each fix's level and speed limits
    std::shared_ptr<sf::VertexArray> mRouteVerts;
    std::shared_ptr<sf::VertexArray> mHoldVerts;          // racetracks of the aircraft holding
    std::vector<std::shared_ptr<sf::Text>> mStackLabels;  // who holds where, top down
    std::vector<std::shared_ptr<sf::Text>> mRouteLabels;
    void DrawHolds();
    void DrawRoute(const Aircraft& aircraft);
    [[nodiscard]] RangeEnd RangeEndAt(sf::Vector2f screen) const;
    void DrawRangeLines();

    // Predictive path trace for the selected aircraft
    std::shared_ptr<sf::VertexArray> mPredictivePath;

    // Live-seeded game: real traffic source, its tracks, and which real aircraft each game
    // aircraft came from (drawn as a ghost: where the real one actually is)
    std::unique_ptr<TrafficSource> mSeed;
    std::optional<LiveTraffic> mSeedTraffic;
    std::map<SquawkCode, std::string> mGhostOf;  // game aircraft -> icao24
    std::set<std::string> mSeeded;               // icao24s already brought into this game
    std::shared_ptr<sf::VertexArray> mGhosts;
    std::shared_ptr<sf::Text> mAttributionText;
    std::shared_ptr<EventCues> mEventCues;
    std::shared_ptr<AlertList> mAlertList;
    std::map<SquawkCode, std::string> mFlags;  // each aircraft's tag, for the strips
    std::shared_ptr<ClearancePanel> mPanel;  // the selected aircraft's clearances
    std::shared_ptr<GameSidebar> mSidebar;   // status, buttons, panel and log on the left
    std::shared_ptr<SettingsPanel> mSettings;  // in the panel's place while open
    SoundCues mSound;
    float mSinceConflictCue = 0.f;  // the conflict warble repeats while it lasts
    bool mSettingsOpen = false;
    Settings::_Menu* mOptions = nullptr;
    std::size_t mTrailDots = 5;
    float mVectorSecs = 60.f;
    unsigned mLabelPx = 11;
    bool mRings = true;
    void ApplyOptions();
    void HandleSettings(SettingsPanel::Action action);
    sf::FloatRect mScope;                    // the rest of the window: the radar

    [[nodiscard]] Aircraft* Selected();
    void Select(const SquawkCode& squawk);  // and put its name in the command line
    void CycleSelection(int step);          // +1 next, -1 previous, in squawk order
    // The fixes and active runways, for completion and hints
    [[nodiscard]] std::pair<std::vector<std::string>, std::vector<std::string>> Names() const;
    void Complete();                        // Tab while typing: the verb, fix or runway
    void Deselect();
    void StepSpeed(int dir);
    // Carry out a command for the selected aircraft ("FL 120") and show the reply
    void Issue(const std::string& command);  // PgUp / PgDn: next / previous game speed
    void SyncShapes(float dt);
    [[nodiscard]] bool IsPaused() const;  // F2, or the help panel open
    bool mPaused = false;
    bool mWantsMenu = false;
    bool mScoreRecorded = false;  // this game's score was checked against the best
    void RecordScore();
    // Tutorial: on, its prompt, and highlights around the control to use
    bool mTutorial = false;
    std::shared_ptr<sf::RectangleShape> mPromptBg;
    std::shared_ptr<sf::Text> mPromptText;
    std::vector<std::shared_ptr<sf::RectangleShape>> mHighlights;
    float mTutorialClock = 0.f;  // for the highlights' pulse
    // The step reached: 0 select, 1 slow down, 2 clear ILS, 3 watch it land, 4 done
    [[nodiscard]] int TutorialStep() const;
    void AddTutorialAircraft();
    void DrawTutorial(float dt);
    void RebuildScope();  // static layers, after a zoom
    std::shared_ptr<sf::VertexArray> mWindArrow;  // top left of the scope
    std::shared_ptr<sf::Text> mWindText;
    void LayOutHud();     // command line, overlay, attribution: after a resize
    void DrawPredictivePath(const Aircraft& aircraft);
    void UpdateSeed(float dt);  // spawn from real traffic, rebuild ghosts

    std::string mAirport;   // ICAO code, empty = built-in: for the saved game
    std::string mSavePath;  // empty = not saving
    float mSinceSave = 0.f;
    void Save();
};
