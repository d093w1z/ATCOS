#pragma once
#include <SFML/Graphics.hpp>
#include <deque>
#include <optional>
#include <string>

#include "ScreenTransform.hpp"
#include "core/aircraft.hpp"

// Radar blip, velocity vector, trail and data block for one aircraft. Holds no flight
// state of its own: call Sync() each frame with the aircraft it represents.
class AircraftShape : public sf::Drawable
{
   public:
    explicit AircraftShape(float size = 8.f);

    struct Highlight
    {
        bool selected = false;
        bool conflict = false;
        bool proximity = false;
        bool expanded = false;  // full block, as when selected (under the mouse)
        bool pending = false;   // not accepted yet: another sector's
        bool transferred = false;  // sent on to tower or centre: drawn dim
        std::string alert;         // safety net tag over the block: "CNF", "STCA", "WAKE 3.1/5"
    };

    // What the scope shows for any target: a simulated aircraft or a real one
    struct Blip
    {
        Vec2 position;  // world NM
        float trackDeg;
        float speedKt;
        std::string label;      // data block text
        bool editable = false;  // its fields are a game aircraft's (StateLabel's layout)
    };

    void Sync(const Blip& blip, Highlight highlight, const ScreenTransform& transform);
    // `airspace` names the fix an aircraft is sent direct to
    void Sync(const Aircraft& aircraft, Highlight highlight, const ScreenTransform& transform,
              const Airspace* airspace = nullptr);

    // Trail dots kept (0 = no trail), the data block's text size, and how far ahead the
    // speed vector reaches (0 = none)
    void SetStyle(std::size_t trailDots, unsigned labelPx, float vectorSecs)
    {
        mTrailDots = trailDots;
        mLabelPx = labelPx;
        mVectorSecs = vectorSecs;
    }

    // Put the data block's top left here (screen px): it keeps that place relative to the
    // blip from now on, and Declutter leaves it there
    void PinBlock(sf::Vector2f topLeft);
    // Set the leader line by hand: turn it one of 8 steps (+1 clockwise), make it long or
    // short. Declutter leaves it there from then on.
    void TurnLeader(int dir);
    void SetLeaderLong(bool isLong);
    [[nodiscard]] sf::Vector2f BlockTopLeft() const
    {
        return mBlock.position;
    }

    [[nodiscard]] bool ContainsPoint(const sf::Vector2f& point) const;  // the blip
    [[nodiscard]] bool BlockContains(const sf::Vector2f& point) const;  // the data block

    // The data block's values a controller can change: the level (and cleared level),
    // the speed, and on the full block the heading
    enum class Field
    {
        Level,
        Speed,
        Heading
    };
    // Which of them is at `point`, on a game aircraft's block (not a watched one's)
    [[nodiscard]] std::optional<Field> FieldAt(const sf::Vector2f& point) const;

    // Data block text (UTF-8): `full` adds a line with the heading or fix, speed and type
    [[nodiscard]] static std::string StateLabel(const Aircraft& aircraft, bool full = true,
                                                const Airspace* airspace = nullptr);

    // Moves data blocks around their blips so they overlap each other, other blips and
    // the edges of `area` (the screen minus HUD bars) as little as possible. Call after
    // every shape's Sync() each frame, `dt` seconds apart. A block stays put unless it has
    // overlapped something for a second (or is off `area`), and then moves only to a
    // strictly better spot. The selected aircraft's block is placed first. `labels`: map
    // labels to keep clear of too.
    static void Declutter(const std::vector<AircraftShape*>& shapes, sf::FloatRect area, float dt,
                          const std::vector<sf::FloatRect>& labels = {});

   private:
    float mSize;
    std::size_t mTrailDots = 5;
    float mVectorSecs = 60.f;  // speed vector: where the aircraft will be this far ahead
    unsigned mLabelPx = 11;

    sf::VertexArray mBody;           // diamond blip (5 vertices, LineStrip)
    // Shape cues besides colour: filled in conflict, a second outline when close
    sf::VertexArray mFill;           // TriangleFan, empty unless in conflict
    sf::VertexArray mOuter;          // LineStrip, empty unless in proximity
    sf::VertexArray mVelocityVector; // speed vector showing future position
    sf::VertexArray mLeaderLine;     // thin line from blip to data block
    sf::FloatRect mBlock;            // where the data block is, for clicks and dragging
    sf::Text mLabel;                 // data block text
    sf::CircleShape mRing;           // selection ring (drawn only when selected)
    // Half the separation minimum around an aircraft in proximity or conflict: two rings
    // touching = minimum separation
    sf::CircleShape mSepRing;
    bool mShowSepRing = false;
    std::deque<Vec2> mTrailWorld;         // history positions (world NM), newest first
    std::vector<sf::CircleShape> mTrail;  // trail dots for the current frame

    bool mSelected = false;
    bool mEditable = false;
    bool mAlertLine = false;  // CNF above the fields
    sf::Vector2f mCenter;     // blip, screen px
    sf::Vector2f mBlockSize;  // data block box, px
    int mSlot = 0;            // where the data block sits around the blip
    float mOverlapSecs = 1.f;  // how long the block has overlapped something (new: place now)
    std::optional<sf::Vector2f> mPinned;  // the block's offset from the blip, once moved
    bool mLeaderSet = false;              // the leader line was set by hand

    [[nodiscard]] sf::Vector2f LeaderEnd(int slot) const;
    [[nodiscard]] sf::FloatRect BlockRect(int slot) const;
    void PlaceBlock(int slot);

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
