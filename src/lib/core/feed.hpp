#pragma once
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "traffic.hpp"

// One poll of a readsb-style JSON API ("v2" format, used by adsb.lol and adsb.fi)
struct ReadsbSnapshot
{
    double now = 0.0;  // server time, Unix seconds
    std::vector<TrafficReport> reports;  // airborne aircraft with position and velocity
};

// Throws std::exception on malformed JSON. Report times are server time minus the
// report's age, so polls that see the same report give it the same time.
[[nodiscard]] ReadsbSnapshot ParseReadsb(const std::string& body);

// A public ADS-B API and the terms its data comes with
struct FeedProvider
{
    std::string name;
    std::string attribution;  // must be shown wherever the data is shown
    std::string url;          // area query around the requested point
};

// "adsb.lol" or "adsb.fi"; nullopt for anything else. Radius is clamped to the APIs' 250 NM.
[[nodiscard]] std::optional<FeedProvider> MakeFeedProvider(const std::string& name, GeoPoint at,
                                                           float radiusNM);

[[nodiscard]] double WallClockSeconds();  // Unix time

// Polls a feed on a worker thread. `fetch` returns the response body or throws; it runs
// only on the worker thread. Results are collected with Drain() from the main thread.
class LiveFeed
{
   public:
    using Fetch = std::function<std::string()>;

    struct Status
    {
        int successes = 0;
        double lastSuccess = 0.0;  // wall clock, Unix seconds
        double clockOffset = 0.0;  // server minus local clock at the last success
        std::string lastError;     // empty once a poll succeeds again
    };

    LiveFeed(Fetch fetch, std::chrono::milliseconds interval);
    ~LiveFeed();
    LiveFeed(const LiveFeed&) = delete;
    LiveFeed& operator=(const LiveFeed&) = delete;

    // Reports received since the last call
    [[nodiscard]] std::vector<TrafficReport> Drain();
    [[nodiscard]] Status GetStatus() const;

   private:
    Fetch mFetch;
    std::chrono::milliseconds mInterval;

    mutable std::mutex mMutex;  // guards everything below, and wakes the worker to stop
    std::condition_variable mWake;
    bool mStop = false;
    std::vector<TrafficReport> mPending;
    Status mStatus;

    std::thread mWorker;  // last: starts after the members it uses exist
    void Run();
};

// Where real traffic comes from: a recording (played at `speed`, looping) or a live feed
// (real time). Owns the clock that reports and tracks are judged by.
class TrafficSource
{
   public:
    TrafficSource(ReplaySource replay, float speed);
    TrafficSource(std::unique_ptr<LiveFeed> feed, std::string name, GeoPoint centre,
                  std::string attribution);

    // Advance by dt real seconds; returns the reports that arrived. `restarted` is set when
    // a recording loops back to its start (existing tracks should be dropped).
    [[nodiscard]] std::vector<TrafficReport> Poll(float dt, bool& restarted);

    [[nodiscard]] double Clock() const { return mClock; }  // replay seconds, or Unix time
    [[nodiscard]] float Speed() const { return mSpeed; }
    [[nodiscard]] bool IsLive() const { return mFeed != nullptr; }
    [[nodiscard]] const std::string& Name() const { return mName; }
    [[nodiscard]] GeoPoint Centre() const { return mCentre; }
    [[nodiscard]] const std::string& Attribution() const { return mAttribution; }
    [[nodiscard]] LiveFeed::Status FeedStatus() const;  // live only

   private:
    std::optional<ReplaySource> mReplay;
    std::unique_ptr<LiveFeed> mFeed;
    std::string mName;
    GeoPoint mCentre;
    std::string mAttribution;
    float mSpeed = 1.f;
    double mClock = 0.0;
};
