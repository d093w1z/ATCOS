#include "ClearancePanel.hpp"

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Mouse.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/simulation.hpp"

namespace
{
constexpr float kPadPx = 12.f;
constexpr float kRowPx = 28.f;
constexpr float kButtonPx = 24.f;
constexpr std::array<float, 3> kStep{5.f, 10.f, 10.f};  // 5°, 10 kt, 1000 ft
constexpr std::array<const char*, 3> kVerbs{"HDG", "SPD", "FL"};
constexpr std::array<const char*, 3> kLabels{"HDG", "SPD", "ALT"};
// A held -/+ repeats after this long, this often
constexpr float kRepeatDelaySec = 0.4f;
constexpr float kRepeatSec = 0.08f;

std::string Heading(float deg)
{
    int h = static_cast<int>(std::lround(deg)) % 360;
    if (h <= 0) h += 360;
    char text[8];
    std::snprintf(text, sizeof text, "%03d", h);
    return text;
}

std::string Shown(ClearancePanel::Field field, float value)
{
    switch (field)
    {
        case ClearancePanel::Field::Heading:
            return Heading(value);
        case ClearancePanel::Field::Speed:
            return std::to_string(static_cast<int>(std::lround(value)));
        case ClearancePanel::Field::Level:
            return LevelName(value);
    }
    return {};
}

std::size_t Index(ClearancePanel::Field field)
{
    return static_cast<std::size_t>(field);
}

Aircraft::ILSTarget IlsTarget(const Runway& rwy)
{
    return {rwy.headingDeg, rwy.thresholdX, rwy.thresholdY, kGlideslopeFLPerNM};
}

// A heading replaces a direct-to, but goes with an ILS clearance: fly it to join
bool IsDct(const std::optional<std::string>& route)
{
    return route && route->rfind("DCT ", 0) == 0;
}
}  // namespace

float ClearancePanel::Value(Field field) const
{
    return mPending.value[Index(field)].value_or(mCleared[Index(field)]);
}

void ClearancePanel::Step(Field field, int dir)
{
    const std::size_t i = Index(field);
    const float v = Value(field);
    float next = dir > 0 ? std::floor(v / kStep[i]) * kStep[i] + kStep[i]
                         : std::ceil(v / kStep[i]) * kStep[i] - kStep[i];
    if (field == Field::Heading)
    {
        next = std::fmod(next + 360.f, 360.f);
        if (IsDct(mPending.route)) mPending.route.reset();
    }
    else
    {
        next = std::clamp(next, mMin[i], mMax[i]);
    }
    mPending.value[i] = next;
}

void ClearancePanel::SetHeading(float deg)
{
    mPending.value[Index(Field::Heading)] = std::fmod(std::round(deg) + 360.f, 360.f);
    if (IsDct(mPending.route)) mPending.route.reset();
}

void ClearancePanel::SetDirect(const std::string& fix)
{
    // A direct-to replaces a heading, and an ILS clearance (one route clearance at a time)
    mPending.route = "DCT " + fix;
    mPending.value[Index(Field::Heading)].reset();
}

void ClearancePanel::Edit(Field field)
{
    if (mEditing) FinishEdit();
    mEditing = field;
    mEditText.clear();
}

bool ClearancePanel::HasPending() const
{
    return mPending.route || std::any_of(mPending.value.begin(), mPending.value.end(),
                                         [](const auto& v) { return v.has_value(); });
}

std::string ClearancePanel::PendingCommand() const
{
    // Level and speed first: a heading or an ILS clearance comes last
    std::string command;
    for (const Field f : {Field::Level, Field::Speed, Field::Heading})
        if (const auto& v = mPending.value[Index(f)])
            command += (command.empty() ? "" : " ") + std::string(kVerbs[Index(f)]) + " " +
                       std::to_string(static_cast<int>(std::lround(*v)));
    if (mPending.route) command += (command.empty() ? "" : " ") + *mPending.route;
    return command;
}

std::optional<std::string> ClearancePanel::TakePending()
{
    if (mEditing) FinishEdit();
    if (!HasPending()) return std::nullopt;
    std::string command = PendingCommand();
    ClearPending();
    return command;
}

void ClearancePanel::ClearPending()
{
    mPending = {};
    mEditing.reset();
    mHeld.reset();
}

void ClearancePanel::Preview(Aircraft& aircraft, const Airspace& airspace) const
{
    // As Simulation::Execute would apply it
    if (const auto& v = mPending.value[Index(Field::Level)]) aircraft.AssignLevel(*v);
    if (const auto& v = mPending.value[Index(Field::Speed)]) aircraft.AssignSpeed(*v);
    if (const auto& v = mPending.value[Index(Field::Heading)]) aircraft.AssignHeading(*v);
    if (!mPending.route) return;
    const std::string& route = *mPending.route;
    const std::string name = route.substr(4);  // after "DCT " or "ILS "
    if (route.rfind("DCT ", 0) == 0)
    {
        if (aircraft.DirectTo(name)) return;  // on along its route from there
        if (const Waypoint* wp = airspace.FindFix(name)) aircraft.SetWaypoint({wp->x, wp->y});
    }
    else if (const Runway* rwy = airspace.FindRunway(name))
    {
        (void) aircraft.ArmILS(IlsTarget(*rwy));
    }
}

void ClearancePanel::AddIlsStatus(const Aircraft& aircraft, const Airspace& airspace, float x,
                                  float& y)
{
    const auto past = [&](const Runway& rwy)
    { return aircraft.CheckIls(IlsTarget(rwy)).join == Aircraft::IlsJoin::Never; };
    for (const auto& rwy : airspace.runways)  // grey out the runways it is past
        for (auto& b : mButtons)
            if (b.command == "ILS " + rwy.id && past(rwy)) b.look.enabled = false;

    // Then say what an ILS clearance would do: for the pending runway, else the first
    // active one it can still use, else the first active one
    const Runway* shown = nullptr;
    for (const auto& rwy : airspace.runways)
    {
        if (!rwy.active) continue;
        if (mPending.route == "ILS " + rwy.id)
        {
            shown = &rwy;
            break;
        }
        if (!shown || (past(*shown) && !past(rwy))) shown = &rwy;
    }
    if (!shown) return;

    // Judged on the heading it will have been cleared to
    Aircraft cleared = aircraft;
    cleared.SetHeading(Value(Field::Heading));
    const auto [join, glideslope] = cleared.CheckIls(IlsTarget(*shown));
    static constexpr float kHighMarginFL = 5.f;  // as the readback's HIGH warning
    std::string text = shown->id + ": ";
    sf::Color color = theme::kGood;
    if (join == Aircraft::IlsJoin::Never)
    {
        text += "past the runway";
        color = theme::kTextMuted;
    }
    else if (join == Aircraft::IlsJoin::Later)
    {
        text += "joins the localiser ahead";
        color = theme::kText;
    }
    else if (Value(Field::Level) > glideslope + kHighMarginFL)
    {
        text += "HIGH, descend to " + LevelName(std::max(static_cast<float>(kMinAssignedFL),
                                                         std::floor(glideslope / 10.f) * 10.f));
        color = theme::kWarning;
    }
    else
    {
        text += "ready to join";
    }
    AddText(text, {x, y - theme::Px(4.f)}, color, 11);
    y += theme::Px(16.f);
}

void ClearancePanel::AddText(const std::string& text, sf::Vector2f pos, sf::Color color,
                             unsigned px)
{
    sf::Text t(UiFont(), text, theme::TextPx(px));
    t.setFillColor(color);
    t.setPosition(pos);
    mTexts.push_back(std::move(t));
}

void ClearancePanel::Sync(const std::string& name, const Aircraft& aircraft,
                          const Airspace& airspace, sf::Vector2f topLeft, float width)
{
    if (name != mName) ClearPending();  // another aircraft
    mName = name;
    mTexts.clear();
    mButtons.clear();
    mRows.clear();

    const auto& perf = aircraft.GetPerf();
    mCleared = {aircraft.GetTargetHeading(), aircraft.GetTargetSpeed(),
                static_cast<float>(aircraft.GetTargetFlightLevel())};
    mMin = {0.f, perf.minSpeedKt, static_cast<float>(kMinAssignedFL)};
    mMax = {360.f, perf.maxSpeedKt, static_cast<float>(perf.maxFL)};

    const float pad = theme::Px(kPadPx);
    const float row = theme::Px(kRowPx);
    float y = topLeft.y;
    const auto at = [&](float x, float dy = 0.f) { return sf::Vector2f{topLeft.x + x, y + dy}; };

    // Who it is, what it has to do, and what it is doing now
    const FlightPlan& plan = aircraft.GetFlightPlan();
    AddText(name, at(pad), theme::kSelected, 16);
    AddText(std::string(perf.icaoCode) + " " + perf.wtcLabel,
            at(pad + theme::Px(100.f), theme::Px(3.f)), theme::kTextMuted, 12);
    if (!plan.origin.empty() || !plan.destination.empty())
    {
        // Where it flies from and to, as on its strip
        const std::string trip = (plan.origin.empty() ? "?" : plan.origin) + "-" +
                                 (plan.destination.empty() ? "?" : plan.destination);
        const sf::Text probe(UiFont(), trip, theme::TextPx(12));
        AddText(trip, at(width - pad - probe.getLocalBounds().size.x, theme::Px(3.f)),
                theme::kTextMuted, 12);
    }
    y += theme::Px(24.f);
    const bool departure = plan.kind == FlightPlan::Kind::Departure;
    const std::string task = plan.IsArrival()
                                 ? "ARR  land on the ILS"
                                 : std::string(departure ? "DEP  " : "") + "EXIT " + plan.exitFix +
                                       " " + LevelName(static_cast<float>(plan.exitFL));
    using Control = FlightPlan::Control;
    std::string mode;
    if (plan.control == Control::Transferred)
        mode = plan.IsArrival() ? "with tower" : "with centre";
    else if (plan.control == Control::Pending)
        mode = "not accepted";
    else if (aircraft.IsHolding())
        mode = "holding " + aircraft.GetHold()->fix;
    else if (aircraft.IsOnILS())
    {
        switch (aircraft.GetApproachMode())
        {
            case Aircraft::ApproachMode::Armed:
                mode = "ILS armed";
                break;
            case Aircraft::ApproachMode::OnGlideslope:
                mode = "on glideslope";
                break;
            default:
                mode = "joining ILS";
                break;
        }
    }
    else if (const auto& wp = aircraft.GetWaypoint())
    {
        mode = "inbound";  // arrivals head for the field
        for (const auto& fix : airspace.fixes)
            if (std::hypot(fix.x - wp->x, fix.y - wp->y) < 0.01f) mode = "DCT " + fix.name;
    }
    AddText(task, at(pad), theme::kText, 11);
    if (!mode.empty())
    {
        const sf::Text probe(UiFont(), mode, theme::TextPx(11));
        AddText(mode, at(width - pad - probe.getLocalBounds().size.x),
                plan.control == Control::Assumed ? theme::kGood : theme::kText, 11);
    }
    y += theme::Px(24.f);

    // Heading, speed, level: now | - new +
    const float stepW = theme::Px(30.f);
    const float valueW = theme::Px(68.f);
    const float h = theme::Px(kButtonPx);
    const float colNow = pad + theme::Px(36.f);
    const float colPlus = width - pad - stepW;
    const float colValue = colPlus - theme::Px(4.f) - valueW;
    const float colMinus = colValue - theme::Px(4.f) - stepW;
    AddText("now", at(colNow), theme::kTextMuted, 10);
    AddText("new", at(colValue + theme::Px(4.f)), theme::kTextMuted, 10);
    y += theme::Px(16.f);

    const auto level = static_cast<float>(aircraft.GetFlightLevel());
    const float target = mCleared[Index(Field::Level)];
    const std::array<std::string, 3> now{
        Heading(aircraft.GetHeading()),
        std::to_string(static_cast<int>(std::lround(aircraft.GetSpeed()))) + " kt",
        LevelName(level) + (target > level + 0.5f   ? " ^"
                            : target < level - 0.5f ? " v"
                                                    : "")};
    for (const Field f : {Field::Heading, Field::Speed, Field::Level})
    {
        const std::size_t i = Index(f);
        mRows.emplace_back(sf::FloatRect(at(0.f, -theme::Px(2.f)), {width, row}), f);
        AddText(kLabels[i], at(pad, theme::Px(4.f)), theme::kTextMuted, 13);
        AddText(now[i], at(colNow, theme::Px(5.f)), theme::kText, 12);
        const bool editing = mEditing == f;
        mButtons.push_back({{{at(colMinus), {stepW, h}}, "-"}, Kind::Step, f, -1, {}});
        mButtons.push_back({{{at(colValue), {valueW, h}},
                             editing ? mEditText + "_" : Shown(f, Value(f)),
                             editing || mPending.value[i].has_value()},
                            Kind::Edit,
                            f,
                            0,
                            {}});
        mButtons.push_back({{{at(colPlus), {stepW, h}}, "+"}, Kind::Step, f, 1, {}});
        y += row;
    }

    // Buttons that flow and wrap after a label: fixes, runways, hand-off
    const auto buttonRow = [&](const std::string& label, const std::vector<std::string>& names,
                               const std::string& verb, Kind kind)
    {
        AddText(label, at(pad, theme::Px(4.f)), theme::kTextMuted, 12);
        float x = colNow;
        for (const auto& n : names)
        {
            const sf::Text probe(UiFont(), n, theme::TextPx(12));
            const float w = probe.getLocalBounds().size.x + theme::Px(16.f);
            if (x + w > width - pad && x > colNow)
            {
                x = colNow;
                y += row;
            }
            const std::string command = verb + " " + n;
            mButtons.push_back({{{at(x), {w, h}}, n, mPending.route == command},
                                kind,
                                Field::Heading,
                                0,
                                kind == Kind::Command ? verb : command});
            x += w + theme::Px(4.f);
        }
        y += row;
    };
    // Direct to: the fixes still ahead on its route if it has one, else the gates; and
    // back onto the route after vectors
    std::vector<std::string> fixes;
    for (const auto& leg : aircraft.RemainingRoute()) fixes.push_back(leg.fix);
    if (fixes.empty())
        for (const auto& fix : airspace.fixes) fixes.push_back(fix.name);
    if (!fixes.empty()) buttonRow("DCT", fixes, "DCT", Kind::Route);
    if (!aircraft.IsOwnNav() && !aircraft.RemainingRoute().empty())
        buttonRow("", {"RESUME ROUTE"}, "RES", Kind::Command);
    // Hold at the next fix on its route, or the one it is going direct to
    if (!aircraft.IsHolding() && !aircraft.IsOnILS())
        if (const RouteLeg* next = aircraft.NextFix())
            buttonRow("", {"HOLD AT " + next->fix}, "HOLD " + next->fix, Kind::Command);
    if (plan.IsArrival())
    {
        std::vector<std::string> runways;
        for (const auto& rwy : airspace.runways)
            if (rwy.active) runways.push_back(rwy.id);
        buttonRow("ILS", runways, "ILS", Kind::Route);
        if (!aircraft.IsOnILS()) AddIlsStatus(aircraft, airspace, topLeft.x + pad, y);
        // Established on the localiser: tower's from here
        const auto approach = aircraft.GetApproachMode();
        if (plan.control != Control::Transferred &&
            (approach == Aircraft::ApproachMode::Intercepting ||
             approach == Aircraft::ApproachMode::OnGlideslope))
            buttonRow("", {"CONTACT TOWER"}, "TWR", Kind::Command);
    }
    else if (plan.control != Control::Transferred)
    {
        buttonRow("", {"HAND OFF"}, "HND", Kind::Command);
    }
    if (plan.control == Control::Pending) buttonRow("", {"ACCEPT"}, "ACC", Kind::Command);

    // Send or drop what has been set up
    y += theme::Px(4.f);
    const bool pending = HasPending() || mEditing.has_value();
    const float half = (width - 2.f * pad - theme::Px(6.f)) / 2.f;
    const float tall = theme::Px(28.f);
    Button send{{{at(pad), {half, tall}}, "SEND  Enter", pending}, Kind::Send};
    send.look.enabled = pending;
    Button cancel{{{at(pad + half + theme::Px(6.f)), {half, tall}}, "CANCEL  Esc"}, Kind::Cancel};
    cancel.look.enabled = pending;
    mButtons.push_back(send);
    mButtons.push_back(cancel);
    y += tall + theme::Px(6.f);

    // What SEND will give, as it would be typed: the command line takes the same
    if (HasPending())
        AddText("= " + name + " " + PendingCommand(), at(pad), theme::kWarning, 11);
    else
        AddText("-/+, wheel or click a value, then SEND", at(pad), theme::kTextMuted, 10);
    y += theme::Px(16.f);

    mBounds = {topLeft, {width, y - topLeft.y}};
    mBottom = y;
}

void ClearancePanel::SyncEmpty(sf::Vector2f topLeft, float width,
                               const std::map<SquawkCode, Aircraft>& traffic,
                               const std::map<SquawkCode, std::string>& flags)
{
    ClearPending();
    mName.clear();
    mTexts.clear();
    mButtons.clear();
    mRows.clear();
    const float pad = theme::Px(kPadPx);
    float y = topLeft.y;

    // The strip bay: incoming first, then ours; not what has been handed on
    using Control = FlightPlan::Control;
    std::vector<std::pair<SquawkCode, const Aircraft*>> strips;
    for (const Control c : {Control::Pending, Control::Assumed})
        for (const auto& [squawk, ac] : traffic)
            if (ac.GetFlightPlan().control == c) strips.emplace_back(squawk, &ac);
    // What needs attention first: separation, then a hand-off due, then the new ones
    const auto flagOf = [&](const SquawkCode& sq)
    {
        const auto it = flags.find(sq);
        return it == flags.end() ? std::string() : it->second;
    };
    const auto rank = [&](const auto& strip)
    {
        const std::string f = flagOf(strip.first);
        if (f == "CNF") return 0;
        if (f == "STCA" || f == "WAKE") return 1;
        if (!f.empty()) return 2;
        return strip.second->GetFlightPlan().control == Control::Pending ? 3 : 4;
    };
    std::stable_sort(strips.begin(), strips.end(),
                     [&](const auto& x, const auto& y) { return rank(x) < rank(y); });
    static constexpr std::size_t kMaxStrips = 8;
    const float stripH = theme::Px(34.f);
    for (std::size_t i = 0; i < strips.size() && i < kMaxStrips; ++i)
    {
        const auto& [squawk, ac] = strips[i];
        const FlightPlan& plan = ac->GetFlightPlan();
        const bool pending = plan.control == Control::Pending;
        const sf::Color col = pending ? theme::kText : theme::kGood;
        const sf::Vector2f at{topLeft.x + pad, y};
        mButtons.push_back({{{at, {width - 2.f * pad, stripH - theme::Px(3.f)}}, ""},
                            Kind::Select,
                            Field::Heading,
                            0,
                            squawk.GetString()});
        char line1[64];
        std::snprintf(
            line1, sizeof line1, "%-7s %-4s %s-%s", Simulation::DisplayName(squawk, *ac).c_str(),
            GetPerformance(ac->GetType()).icaoCode, plan.origin.c_str(), plan.destination.c_str());
        const char* kind = plan.IsArrival()                           ? "ARR"
                           : plan.kind == FlightPlan::Kind::Departure ? "DEP"
                                                                      : "OVF";
        const std::string line2 =
            std::string(kind) + " " +
            (plan.IsArrival() ? "via " + plan.entryFix
                              : plan.exitFix + " " + LevelName(static_cast<float>(plan.exitFL)));
        AddText(line1, at + sf::Vector2f{theme::Px(5.f), theme::Px(2.f)}, col, 11);
        AddText(line2, at + sf::Vector2f{theme::Px(5.f), theme::Px(16.f)}, theme::kTextMuted, 10);
        // On the right: what it needs, else NEW for one to accept
        const std::string flag = flagOf(squawk);
        const std::string marker = !flag.empty() ? flag : pending ? "NEW" : "";
        if (!marker.empty())
        {
            const sf::Text probe(UiFont(), marker, theme::TextPx(10));
            AddText(marker,
                    at + sf::Vector2f{width - 2.f * pad - theme::Px(6.f) -
                                          probe.getLocalBounds().size.x,
                                      theme::Px(16.f)},
                    flag == "CNF"   ? theme::kAlertText
                    : !flag.empty() ? theme::kWarning
                                    : theme::kText,
                    10);
        }
        y += stripH;
    }
    if (strips.size() > kMaxStrips)
    {
        AddText("+" + std::to_string(strips.size() - kMaxStrips) + " more", {topLeft.x + pad, y},
                theme::kTextMuted, 10);
        y += theme::Px(16.f);
    }
    if (!strips.empty()) y += theme::Px(6.f);
    AddText("Click a strip or an aircraft,\nor press Tab", {topLeft.x + pad, y}, theme::kTextMuted,
            11);
    y += theme::Px(34.f);
    mBounds = {topLeft, {width, y - topLeft.y}};
    mBottom = y;
}

void ClearancePanel::FinishEdit()
{
    const auto field = std::exchange(mEditing, std::nullopt);
    if (!field || mEditText.empty()) return;
    auto v = static_cast<float>(std::stoi(mEditText));  // digits only, at most five
    const std::size_t i = Index(*field);
    switch (*field)
    {
        case Field::Heading:
            SetHeading(v);
            return;
        case Field::Level:
            if (v >= 1000.f) v /= 100.f;  // typed in feet
            break;
        case Field::Speed:
            break;
    }
    mPending.value[i] = std::clamp(v, mMin[i], mMax[i]);
}

std::optional<std::string> ClearancePanel::Press(const Button& button)
{
    switch (button.kind)
    {
        case Kind::Command:
            ClearPending();
            return button.command;
        case Kind::Step:
            Step(button.field, button.dir);
            return std::nullopt;
        case Kind::Edit:
            Edit(button.field);
            return std::nullopt;
        case Kind::Route:
            if (mPending.route == button.command)
            {
                mPending.route.reset();
            }
            else
            {
                mPending.route = button.command;
                if (IsDct(mPending.route)) mPending.value[Index(Field::Heading)].reset();
            }
            return std::nullopt;
        case Kind::Send:
            return TakePending();
        case Kind::Cancel:
            ClearPending();
            return std::nullopt;
        case Kind::Select:
            return "SELECT " + button.command;
    }
    return std::nullopt;
}

std::optional<std::string> ClearancePanel::HandleEvent(const sf::Event& event, bool& consumed)
{
    consumed = false;
    if (const auto* mm = event.getIf<sf::Event::MouseMoved>())
    {
        mMouse = sf::Vector2f(mm->position);
        return std::nullopt;
    }
    if (event.is<sf::Event::MouseButtonReleased>())
    {
        mHeld.reset();
        return std::nullopt;
    }

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>())
    {
        const sf::Vector2f p(mb->position);
        if (!mBounds.contains(p))
        {
            if (mEditing) FinishEdit();  // clicking away keeps what was typed, pending
            return std::nullopt;
        }
        consumed = true;
        if (mb->button != sf::Mouse::Button::Left) return std::nullopt;
        for (std::size_t i = 0; i < mButtons.size(); ++i)
        {
            const Button& b = mButtons[i];
            if (!b.look.enabled || !b.look.bounds.contains(p)) continue;
            if (mEditing && !(b.kind == Kind::Edit && b.field == *mEditing) && b.kind != Kind::Send)
                FinishEdit();
            if (b.kind == Kind::Step)
            {
                mHeld = i;
                mHeldFor = 0.f;
            }
            return Press(b);
        }
        return std::nullopt;
    }

    if (const auto* ws = event.getIf<sf::Event::MouseWheelScrolled>())
    {
        const sf::Vector2f p(ws->position);
        if (!mBounds.contains(p)) return std::nullopt;
        consumed = true;
        if (ws->delta == 0.f) return std::nullopt;
        for (const auto& [bounds, field] : mRows)
            if (bounds.contains(p)) Step(field, ws->delta > 0.f ? 1 : -1);
        return std::nullopt;
    }

    if (!mEditing) return std::nullopt;
    using Key = sf::Keyboard::Key;
    if (const auto* kp = event.getIf<sf::Event::KeyPressed>())
    {
        // Function keys and the game speed still work while typing
        if ((kp->code >= Key::F1 && kp->code <= Key::F15) || kp->code == Key::PageUp ||
            kp->code == Key::PageDown)
            return std::nullopt;
        consumed = true;
        switch (kp->code)
        {
            case Key::Enter:  // the value, and everything else pending
                return TakePending();
            case Key::Escape:
                mEditing.reset();
                break;
            case Key::Backspace:
                if (!mEditText.empty()) mEditText.pop_back();
                break;
            case Key::Tab:  // on to the next value
            {
                const auto next = static_cast<Field>((Index(*mEditing) + 1) % 3);
                FinishEdit();
                mEditing = next;
                mEditText.clear();
                break;
            }
            default:
                break;
        }
        return std::nullopt;
    }
    if (const auto* te = event.getIf<sf::Event::TextEntered>())
    {
        consumed = true;
        if (te->unicode >= '0' && te->unicode <= '9' && mEditText.size() < 5)
            mEditText += static_cast<char>(te->unicode);
    }
    return std::nullopt;
}

void ClearancePanel::Update(float dt)
{
    if (!mHeld) return;
    if (*mHeld >= mButtons.size() || !sf::Mouse::isButtonPressed(sf::Mouse::Button::Left) ||
        !mButtons[*mHeld].look.bounds.contains(mMouse))
    {
        mHeld.reset();
        return;
    }
    mHeldFor += dt;
    const Button& b = mButtons[*mHeld];
    while (mHeldFor > kRepeatDelaySec + kRepeatSec)
    {
        Step(b.field, b.dir);
        mHeldFor -= kRepeatSec;
    }
}

void ClearancePanel::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    for (const auto& t : mTexts) target.draw(t, states);
    for (const auto& b : mButtons)
        ui::DrawButton(target, states, b.look, mMouse,
                       b.kind == Kind::Step || b.kind == Kind::Edit ? 14 : 12);
}

std::optional<sf::FloatRect> ClearancePanel::RowBounds(Field field) const
{
    for (const auto& [bounds, f] : mRows)
        if (f == field) return bounds;
    return std::nullopt;
}

std::optional<sf::FloatRect> ClearancePanel::ButtonBounds(const std::string& command) const
{
    for (const Button& b : mButtons)
        if ((command == "SEND" && b.kind == Kind::Send) ||
            (b.kind == Kind::Route && b.command == command))
            return b.look.bounds;
    return std::nullopt;
}
