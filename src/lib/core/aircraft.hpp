#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#ifndef AIRCRAFT_HPP
#define AIRCRAFT_HPP

#include "aircraft_type.hpp"
#include "waypoint.hpp"

class SquawkCode
{
   private:
    unsigned int A = 0, B = 0, C = 0, D = 0;

   public:
    SquawkCode() = default;

    SquawkCode(const std::string& input);

    SquawkCode(const char* input);

    SquawkCode(unsigned int a, unsigned int b, unsigned int c, unsigned int d);

    [[nodiscard]] bool IsValid() const;

    [[nodiscard]] static bool IsValid(unsigned int a, unsigned int b, unsigned int c,
                                      unsigned int d);

    void Set(unsigned int a, unsigned int b, unsigned int c, unsigned int d);

    void Set(const std::string& input);

    [[nodiscard]] std::string GetString() const;

    [[nodiscard]] int GetAsInt() const;

    bool operator==(const SquawkCode& other) const;
    bool operator<(const SquawkCode& other) const;

    friend std::ostream& operator<<(std::ostream& outs, const SquawkCode& s);

    friend std::istream& operator>>(std::istream& ins, SquawkCode& s);

    friend std::string to_string(const SquawkCode& s);
};

struct AircraftState
{
    SquawkCode squawkCode;
    float speed = 0;
    float heading = 0;
    float flightLevel = 0;  // stored as float for smooth interpolation; exposed as uint via API
    struct _position
    {
        float Lat = 0;
        float Long = 0;
    } position;
};

struct AircraftTargetState
{
    float speed = 0;
    float heading = 0;
    float flightLevel = 0;  // float internally; set/get via unsigned int API
};

class Aircraft
{
   public:
    AircraftState mState;
    AircraftTargetState mTargetState;
    std::vector<std::function<void(const AircraftState&)>> m_onStateChanged;

    void NotifyStateChanged()
    {
        update();
    }

   public:
    // ILS approach state (set by game layer via ArmILS)
    enum class ApproachMode { None, Intercepting, OnGlideslope, Landed };

    struct ILSTarget
    {
        float localiserHeadingDeg;    // heading aircraft fly on approach
        float thresholdX, thresholdY; // touchdown point (screen px)
        float glideslopeRatioFLperPx; // FL per px from threshold (~0.21 for 3° slope)
        float captureRangePx = kIlsCaptureRangePx;
        float captureHalfAngleDeg = kIlsCaptureHalfAngleDeg;
    };

    Aircraft();
    virtual ~Aircraft() = default;

    void Update(float dt);
    virtual void update() = 0;

    // Aircraft type and performance
    void SetType(AircraftType t);
    [[nodiscard]] AircraftType GetType() const;
    [[nodiscard]] const AircraftPerformance& GetPerf() const;

    // ILS approach. Returns false (and changes nothing) unless the aircraft is inside the
    // capture cone and heading roughly toward the runway.
    [[nodiscard]] bool ArmILS(const ILSTarget& ils);
    void CancelILS();
    [[nodiscard]] bool IsOnILS() const;
    [[nodiscard]] bool IsLanded() const;
    [[nodiscard]] ApproachMode GetApproachMode() const;

    void SetSquawkCode(const std::string&);
    [[nodiscard]] std::string GetSquawkCode() const;

    void SetHeading(float);
    [[nodiscard]] float GetHeading() const;

    void SetSpeed(float);
    [[nodiscard]] float GetSpeed() const;

    void SetFlightLevel(unsigned int);
    [[nodiscard]] unsigned int GetFlightLevel() const;

    void SetTargetHeading(float);
    [[nodiscard]] float GetTargetHeading() const;

    void SetTargetSpeed(float);
    [[nodiscard]] float GetTargetSpeed() const;

    void SetTargetFlightLevel(unsigned int);
    [[nodiscard]] unsigned int GetTargetFlightLevel() const;

    void SetPosition(float, float);
    [[nodiscard]] const AircraftState::_position& GetPosition() const;

   private:
    AircraftType mType = AircraftType::B737;
    ApproachMode mApproachMode = ApproachMode::None;
    std::optional<ILSTarget> mILSTarget;

    void UpdateILS();
};
#endif
