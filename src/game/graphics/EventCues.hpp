#pragma once
#include <SFML/Graphics.hpp>
#include <vector>

#include "ScreenTransform.hpp"
#include "core/simulation.hpp"

// Short-lived marks on the scope for game events: red rings and a banner for a strike,
// points rising from where an aircraft landed or left
class EventCues : public sf::Drawable
{
   public:
    EventCues();
    // `session`: as it is after this event (its strikes, or Endless)
    void Add(const GameEvent& event, const GameSession& session);
    // `area`: the part of the window that shows the scope
    void Update(float dt, const ScreenTransform& transform, sf::FloatRect area);
    void Clear();

   private:
    struct Cue
    {
        Vec2 position;  // world NM
        float age = 0.f;
        bool strike = false;
        int points = 0;
        std::string warning;  // "GO AROUND", "STCA"...: in amber instead of the points
    };
    std::vector<Cue> mCues;
    sf::Text mBanner;
    sf::RectangleShape mBannerBg;
    float mBannerTime = 0.f;

    // Rebuilt each Update: what draw() shows
    sf::VertexArray mRings{sf::PrimitiveType::Lines};
    std::vector<sf::Text> mPopups;

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
