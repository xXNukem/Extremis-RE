#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "extremis/audio/game_audio.h"
#include "extremis/world/door.h"
#include "platform/sdl/audio/audio_player.h"

#include <algorithm>
#include <iostream>

GameAudio::GameAudio() : player_(std::make_unique<audio::Player>()) {}
GameAudio::~GameAudio() = default;

void GameAudio::load(const std::filesystem::path& directory)
{
    reportedCompletions_ = 0;
    death_.reset();
    std::string error;
    if (!player_->open(directory / "BANK.DSS",error)) {
        std::cerr << "Audio unavailable: " << error << ". Continuing without sound.\n";
        return;
    }
    setMasterGain(masterGain_);
    std::cout << "Audio: " << player_->effectCount() << " original effects; 5000 Hz mono, "
                 "4 voices. Door movement: BANK[27]; footsteps: BANK[7].\n";
}

void GameAudio::destructionAlarm(bool requested)
{
    // Repeated DOS requests sustain one native BANK[14] loop, not four copies.
    player_->trigger(14,vortex::audio::Trigger::sustain,requested);
}

void GameAudio::bombExplosion()
{
    player_->play(29,false,audio::Playback::Once);
}

void GameAudio::beginDeath(DeathSound cause)
{
    if (death_) return;
    death_ = cause;
    // Original direct death branches: AX=0 -> BANK[25], AX=1 -> BANK[26].
    // Native DSS loop semantics are retained; no forced repeat or invented timer.
    player_->play(cause == DeathSound::Oxygen ? 26 : cause == DeathSound::SelfDestruction ? 29 : 25);
}
void GameAudio::pause(bool paused) { player_->pause(paused); }

void GameAudio::setMasterGain(float gain)
{
    masterGain_ = std::clamp(gain,0.f,1.f);
    player_->setVolume(audio::mixerConfig.masterVolume * outputGain());
}

void GameAudio::toggleEffects()
{
    effectsMuted_ = !effectsMuted_;
    setMasterGain(masterGain_);
}

float GameAudio::outputGain() const { return effectsMuted_ ? 0.f : masterGain_; }

void GameAudio::stopEffects()
{
    // 0x13090 stops all four native voices at entry and before GAMEOVER.
    player_->stopAll();
    death_.reset();
}

void GameAudio::endDeath()
{
    if (!death_) return;
    player_->stop(*death_ == DeathSound::Oxygen ? 26 : *death_ == DeathSound::SelfDestruction ? 29 : 25);
    death_.reset();
}

void GameAudio::confirmItemSelection()
{
    // Original cabinet confirmation: 0x18f97..0x18f9f, AX=12, voice 1.
    player_->play(12);
}
void GameAudio::pickupTransfer() { player_->play(26,false,audio::Playback::Once); }
void GameAudio::insertCard() { player_->play(18,false,audio::Playback::Once); }
void GameAudio::interfaceShutters() { player_->play(27,false,audio::Playback::Once); }
void GameAudio::interfaceKey() { player_->play(28); }
void GameAudio::acceptCard() { player_->play(19); }
void GameAudio::elevatorMotor() { player_->play(11,false,audio::Playback::Native); }
void GameAudio::interfaceMotor()
{
    // Inventory zoom: 0x1baa7 / 0x1c038; elevator panel: 0xcfcb / 0xd539.
    // DOS stops voice 0 after each zoom (0xd03a -> 0x13090 -> 0x464a).
    // Stable views omit that animation: play its complete 3853-frame payload once.
    player_->play(11,false,audio::Playback::Once);
}

void GameAudio::update(const game_lab::Level& level, const std::vector<doors::Door>& doors,
                       unsigned footsteps, bool active, std::optional<unsigned> listenerSector)
{
    updateDoors(level,doors,active,listenerSector);
    updateFootsteps(footsteps);
}

void GameAudio::updateFootsteps(unsigned footsteps)
{
    // At most one request per update, even after crossing several thresholds.
    if (footsteps) player_->trigger(7,vortex::audio::Trigger::ifIdle);
}

void GameAudio::updateDoors(const game_lab::Level& level, const std::vector<doors::Door>& doors,
                            bool active, std::optional<unsigned> listenerSector)
{
    const bool moving = active && std::any_of(doors.begin(),doors.end(),[&](const auto& door) {
        if (door.stateIndex>=level.connectionStates.size()) return false;
        if (listenerSector) {
            if (*listenerSector>=level.sectors.size()) return false;
            const auto& walls=level.sectors[*listenerSector].walls;
            if (std::none_of(walls.begin(),walls.end(),[&](const auto& wall) {
                    return (wall.type&0xf000)==0x1000 && wall.extra==door.stateIndex;
                })) return false;
        }
        const auto state=level.connectionStates[door.stateIndex];
        return doors::dos::phase(state)>0 && doors::dos::leafVisible(state);
    });
    // One full effect per movement episode. Keep the latch until movement ends,
    // even when the shorter audio has already finished; never force a repeat or
    // truncate its tail when the door reaches an endpoint.
    const bool started=player_->trigger(27,vortex::audio::Trigger::oncePerActivation,moving);
    const auto stats = player_->statistics(27);
    if (started && stats) std::cout << "Door audio ID=27 request=" << stats->requests
                                    << " decodedFrames=" << stats->decodedFrames << " repeat=off\n";
    if (stats && stats->completed != reportedCompletions_) {
        reportedCompletions_ = stats->completed;
        std::cout << "Door audio ID=27 totals: started=" << stats->started
                  << " completed=" << stats->completed << " sourceFrames=" << stats->sourceFrames
                  << " wraps=" << stats->wraps << '\n';
    }
}

std::optional<audio::PlaybackStats> GameAudio::doorStatistics()
{
    return effectStatistics(27);
}

std::optional<audio::PlaybackStats> GameAudio::effectStatistics(std::size_t id)
{
    return player_->statistics(id);
}

void GameAudio::fireWeapon(unsigned weapon)
{
    if (weapon<6) player_->play(weapon+1); // EXE 0x17ad8..0x17ae0.
}
void GameAudio::emptyWeapon()
{
    // Original queued IDs are deduplicated; do not stack empty clicks every frame.
    player_->trigger(0,vortex::audio::Trigger::ifIdle);
}

void GameAudio::enemyEffect(unsigned bankId)
{
    if (bankId==9 || bankId==10 || bankId==16 || bankId==17)
        player_->play(bankId,false,audio::Playback::Once);
}

bool GameAudio::enabled() const
{
    return player_->effectCount()!=0;
}
