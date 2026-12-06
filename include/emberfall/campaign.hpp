#pragma once

#include "emberfall/game.hpp"
#include "emberfall/scene_stream.hpp"

#include <memory>

namespace ember {

struct Progress {
    unsigned level{};
    SceneId checkpoint{};
    bool complete{};
    unsigned unlocked{};
    friend bool operator==(Progress, Progress) = default;
};

struct Settings {
    float volume{0.65f}, exposure{1};
    bool antialias{true}, fullscreen{}, high_contrast{}, timing_assist{};
    friend bool operator==(Settings, Settings) = default;
};

struct CampaignLevel {
    std::string id, file;
    unsigned district{};
    std::string title, hint;
    std::uint64_t scene_revision{};
};

class Campaign {
public:
    static constexpr unsigned level_limit = 128;
    static constexpr unsigned legacy_levels = 3;
    explicit Campaign(const std::filesystem::path& directory, bool load_visuals = false);

    std::size_t size() const { return levels_.size(); }
    const CampaignLevel& level(std::size_t index) const { return levels_.at(index); }
    unsigned index(std::string_view id) const;
    std::shared_ptr<const Scene> scene(std::size_t index) const;
    std::unique_ptr<Game> load(Progress progress, bool timing_assist = false) const;
    Progress advance(Progress progress, const Game& completed) const;
    Progress read_progress(const std::filesystem::path& path) const;
    void save_progress(const std::filesystem::path& path, Progress progress) const;
    std::uint64_t revision() const { return revision_; }
    bool accepts_legacy(std::uint64_t revision) const;
private:
    void validate(Progress progress) const;
    std::filesystem::path directory_;
    bool load_visuals_{};
    mutable SceneStream stream_;
    std::vector<CampaignLevel> levels_;
    std::uint64_t revision_{}, legacy_revision_{};
};

std::uint64_t fingerprint(std::string_view bytes);
Settings read_settings(const std::filesystem::path& file);
void save_settings(const std::filesystem::path& file, Settings settings);

}
