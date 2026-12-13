#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>
#include "extremis/resources/anm_format.h"
#include "extremis/resources/spr_format.h"
#include "extremis/gameplay/player/player_vitals.h"
#include <string>
#include <vortex/core/timeline.h>

namespace player {
struct DeathResources {
    anm_format::Animation health, oxygen, gameOver, explosion;
    std::vector<spr_format::Image> body, font;
    std::vector<std::string> lines;
};
DeathResources loadDeathResources(const std::filesystem::path& directory);
// Recovered iteration counts, not fixed-second movie durations. A presentation
// pulse substitutes for DOS retrace/unpaced iterations (explicit host adaptation).
class DeathPresentation {
public:
    enum class Stage { Inactive, Tint, Body, MovieReveal, Movie, Hold, Fade,
                       GameOverReveal, Text, Wait, GameOverFade, Finished };
    explicit DeathPresentation(DeathResources resources);
    void begin(DeathCause cause, const std::vector<std::uint32_t>& background);
    void reset();
    void loadExplosion(const std::filesystem::path& directory);
    DeathCause cause() const;
    void advance(double seconds, bool keyPressed=false, bool keyHeld=false);
    Stage stage() const;
    unsigned tintPercent() const;
    bool active() const;
    bool takeSoundStart();
    bool takeSoundStop();
    const std::vector<std::uint32_t>& pixels() const;
private:
    void compose();
    DeathResources resources_;
    DeathCause cause_=DeathCause::None;
    vortex::StageSequence<Stage> playback_{Stage::Inactive};
    unsigned textLength_{};
    bool soundStart_=false, soundStop_=false;
    std::vector<std::uint32_t> background_,pixels_;
};
}
