#pragma once
#include <SFML/Audio.hpp>
#include <array>
#include <vector>

// Short tones for game events, made in code (no sound files): a warble for a conflict,
// a low buzz for an incident, a rising chime for points, two soft beeps for a warning.
// Without an audio device they are silent.
class SoundCues
{
   public:
    enum class Cue
    {
        Conflict,
        Incident,
        Score,
        Warning
    };

    SoundCues();
    SoundCues(const SoundCues&) = delete;
    SoundCues& operator=(const SoundCues&) = delete;

    void Play(Cue cue);
    void SetVolume(float percent);  // 0 = muted

   private:
    std::array<sf::SoundBuffer, 4> mBuffers;
    std::vector<sf::Sound> mSounds;  // one per buffer
    float mVolume = 60.f;
};
