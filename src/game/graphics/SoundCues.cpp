#include "SoundCues.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>

#include "log.hpp"

namespace
{
constexpr unsigned kSampleRate = 44100;

// A sequence of sine tones: (Hz, seconds), 0 Hz = a gap. Each fades in and out over a
// few ms so it doesn't click.
sf::SoundBuffer Tones(std::initializer_list<std::pair<float, float>> parts)
{
    static constexpr float kAmplitude = 9000.f;
    static constexpr float kTwoPi = 6.2831853f;
    std::vector<std::int16_t> samples;
    for (const auto& [hz, seconds] : parts)
    {
        const auto n = static_cast<std::size_t>(seconds * kSampleRate);
        for (std::size_t i = 0; i < n; ++i)
        {
            const float t = static_cast<float>(i) / kSampleRate;
            const float fade = std::min({1.f, t / 0.005f, (seconds - t) / 0.015f});
            const float wave = hz > 0.f ? std::sin(kTwoPi * hz * t) : 0.f;
            samples.push_back(static_cast<std::int16_t>(kAmplitude * fade * wave));
        }
    }
    sf::SoundBuffer buffer;
    if (!buffer.loadFromSamples(samples.data(), samples.size(), 1, kSampleRate,
                                {sf::SoundChannel::Mono}))
        ATCOS_WARN("Cannot make a sound cue");
    return buffer;
}
}  // namespace

SoundCues::SoundCues()
    : mBuffers{Tones({{880.f, 0.12f}, {660.f, 0.12f}, {880.f, 0.12f}, {660.f, 0.12f}}),
               Tones({{196.f, 0.35f}}),
               Tones({{660.f, 0.08f}, {880.f, 0.08f}, {1320.f, 0.14f}}),
               Tones({{520.f, 0.1f}, {0.f, 0.08f}, {520.f, 0.1f}})}
{
    mSounds.reserve(mBuffers.size());
    for (const auto& buffer : mBuffers) mSounds.emplace_back(buffer);
    SetVolume(mVolume);
}

void SoundCues::Play(Cue cue)
{
    if (mVolume <= 0.f) return;
    mSounds[static_cast<std::size_t>(cue)].play();
}

void SoundCues::SetVolume(float percent)
{
    mVolume = percent;
    for (auto& sound : mSounds) sound.setVolume(percent);
}
