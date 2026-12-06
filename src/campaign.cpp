#include "emberfall/campaign.hpp"
#include "emberfall/scene_stream.hpp"

#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace ember {
namespace {

constexpr std::array<std::string_view,Campaign::legacy_levels> opening{
    "aperture", "prism-gallery", "meridian"
};

bool slug(std::string_view id) {
    return !id.empty() && id.size() <= 64 && std::ranges::all_of(id,[](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

std::istringstream checked_payload(const std::filesystem::path& path) {
    const auto raw = read_bounded(path,4096);
    const auto separator = raw.rfind('\n',raw.empty() ? 0 : raw.size()-2);
    if (raw.size() < 3 || raw.back() != '\n' || separator == std::string::npos) {
        throw std::runtime_error("Truncated " + path.string());
    }
    const auto payload = raw.substr(0,separator+1);
    const auto expected = std::to_string(fingerprint(payload));
    if (raw.substr(separator+1,raw.size()-separator-2) != expected) {
        throw std::runtime_error("Checksum mismatch in " + path.string());
    }
    std::istringstream in(payload);
    in.imbue(std::locale::classic());
    return in;
}

void store(const std::filesystem::path& path, std::string payload) {
    payload += std::to_string(fingerprint(payload)) + "\n";
    write_atomic(path,payload);
}

void strict(std::istream& in) {
    if (!in || (in >> std::ws, !in.eof())) throw std::runtime_error("Invalid save record");
}

bool valid(Settings s) {
    return std::isfinite(s.volume) && std::isfinite(s.exposure) &&
           s.volume >= 0 && s.volume <= 1 && s.exposure >= 0.4f && s.exposure <= 2.5f;
}

}

std::uint64_t fingerprint(std::string_view bytes) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const char byte : bytes) hash = (hash ^ static_cast<unsigned char>(byte))*1099511628211ULL;
    return hash;
}

Campaign::Campaign(const std::filesystem::path& directory, bool load_visuals)
    : directory_(directory), load_visuals_(load_visuals), stream_(directory,2*1024*1024) {
    const auto manifest = read_bounded(directory/"campaign.index",32*1024);
    std::istringstream input(manifest);
    std::string row;
    if (!std::getline(input,row) || row != "ember-campaign 1") {
        throw std::runtime_error("Unsupported campaign index");
    }
    std::string legacy;
    std::string identity = manifest;
    unsigned district = 1;
    while (std::getline(input,row)) {
        if (row.empty() || row.starts_with('#')) continue;
        if (row.size() > 512 || levels_.size() == level_limit) throw std::runtime_error("Campaign index bounds");
        CampaignLevel entry;
        std::istringstream fields(row);
        fields.imbue(std::locale::classic());
        fields >> entry.id >> entry.file >> entry.district >> std::quoted(entry.title) >> std::quoted(entry.hint);
        if (!fields || (fields >> std::ws, !fields.eof()) || !slug(entry.id) ||
            !entry.file.ends_with(".scene") || !slug(entry.file.substr(0,entry.file.size()-6)) ||
            entry.title.empty() || entry.title.size() > 80 || entry.hint.empty() || entry.hint.size() > 120 ||
            entry.district < district || entry.district > district+1 || entry.district > 6 ||
            (levels_.size()<opening.size() && (entry.id!=opening[levels_.size()] || entry.district!=1)) ||
            std::ranges::any_of(levels_,[&](const auto& n) { return n.id==entry.id || n.file==entry.file; })) {
            throw std::runtime_error("Invalid campaign index entry: " + row);
        }
        district = entry.district;
        const auto canonical = write_scene(load_scene(directory/entry.file));
        if (levels_.size() < opening.size()) legacy += canonical;
        entry.scene_revision = fingerprint(canonical);
        identity += std::to_string(entry.scene_revision) + "\n";
        levels_.push_back(std::move(entry));
    }
    if (levels_.size() < opening.size()) throw std::runtime_error("Campaign is missing its opening maps");
    legacy_revision_ = fingerprint(legacy);
    revision_ = fingerprint(identity);
}

unsigned Campaign::index(std::string_view id) const {
    const auto found = std::ranges::find(levels_,id,&CampaignLevel::id);
    if (found == levels_.end()) throw std::runtime_error("Unknown campaign level: " + std::string(id));
    return static_cast<unsigned>(found-levels_.begin());
}

bool Campaign::accepts_legacy(std::uint64_t revision) const {
    return revision == legacy_revision_;
}

std::shared_ptr<const Scene> Campaign::scene(std::size_t i) const {
    const auto& entry = level(i);
    const auto handle = stream_.request(entry.file,10);
    auto loaded = stream_.wait(handle,std::chrono::seconds(5));
    if (!loaded) {
        const auto detail = stream_.inspect(handle).error;
        stream_.cancel(handle);
        throw std::runtime_error("Could not load " + entry.id + ": " + detail);
    }
    if (fingerprint(write_scene(*loaded)) != entry.scene_revision) {
        stream_.cancel(handle);
        throw std::runtime_error("Scene changed during campaign: " + entry.id);
    }
    return loaded;
}

void Campaign::validate(Progress progress) const {
    if (progress.level >= size() || progress.unlocked >= size() ||
        (progress.complete && (progress.level+1 != size() || progress.checkpoint))) {
        throw std::runtime_error("Save level outside campaign bounds");
    }
}

std::unique_ptr<Game> Campaign::load(Progress progress, bool timing_assist) const {
    validate(progress);
    const auto source = scene(progress.level);
    std::shared_ptr<MeshLibrary> assets;
    if (load_visuals_) {
        assets = std::make_shared<MeshLibrary>(directory_);
        assets->load(*source);
    }
    auto game = std::make_unique<Game>(*source,false,std::move(assets),timing_assist);
    game->restore_checkpoint(progress.checkpoint);
    return game;
}

Progress Campaign::advance(Progress progress, const Game& game) const {
    validate(progress);
    if (progress.complete || !game.completed() || game.scene_revision() != level(progress.level).scene_revision) throw std::runtime_error("Cannot unlock an unfinished map");
    progress.checkpoint = 0;
    progress.complete = progress.level+1 == size();
    if (!progress.complete) ++progress.level;
    progress.unlocked = std::max(progress.level,progress.unlocked);
    return progress;
}

Progress Campaign::read_progress(const std::filesystem::path& path) const {
    if (!std::filesystem::exists(path)) return {};
    auto in = checked_payload(path);
    std::string magic;
    unsigned version = 0;
    std::uint64_t scene_revision = 0;
    Progress save;
    in >> magic >> version >> scene_revision;
    if (magic != "ember-progress") throw std::runtime_error("Invalid progress record");
    if (version == 3) {
        std::string active, unlocked;
        in >> active >> save.checkpoint >> unlocked >> save.complete;
        strict(in);
        save.level = index(active);
        save.unlocked = index(unlocked);
        if (scene_revision != level(save.level).scene_revision || save.level > save.unlocked) {
            throw std::runtime_error("Save belongs to another level revision");
        }
    } else if (version == 1 || version == 2) {
        in >> save.level >> save.checkpoint;
        if (version == 2) in >> save.complete;
        strict(in);
        if (!accepts_legacy(scene_revision) || save.level >= legacy_levels ||
            (save.complete && (save.level+1 != legacy_levels || save.checkpoint))) {
            throw std::runtime_error("Invalid legacy progress revision or index");
        }
        if (save.complete && size() > legacy_levels) {
            save.level = legacy_levels;
            save.complete = false;
        }
        save.unlocked = save.level;
    } else {
        throw std::runtime_error("Unsupported progress schema");
    }
    validate(save);
    if (save.checkpoint) {
        const auto source = scene(save.level);
        const auto found = source->nodes.find(save.checkpoint);
        if (found == source->nodes.end() || found->second.kind != Kind::checkpoint) {
            throw std::runtime_error("Save references an unknown checkpoint");
        }
    }
    return save;
}

void Campaign::save_progress(const std::filesystem::path& path, Progress progress) const {
    validate(progress);
    const auto& active = level(progress.level);
    if (progress.checkpoint) {
        const auto source = scene(progress.level);
        const auto found = source->nodes.find(progress.checkpoint);
        if (found == source->nodes.end() || found->second.kind != Kind::checkpoint) {
            throw std::runtime_error("Cannot save an unknown checkpoint");
        }
    }
    const auto& unlocked = level(std::max(progress.level,progress.unlocked));
    std::string payload = "ember-progress 3 " + std::to_string(active.scene_revision) + " " + active.id + " " +
        std::to_string(progress.checkpoint) + " " + unlocked.id + " " + (progress.complete ? "1\n" : "0\n");
    store(path,std::move(payload));
}

Settings read_settings(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) return {};
    auto in = checked_payload(path);
    std::string magic;
    unsigned version = 0;
    Settings settings;
    in >> magic >> version >> settings.volume >> settings.exposure >> settings.antialias
       >> settings.fullscreen >> settings.high_contrast;
    if (version == 2) in >> settings.timing_assist;
    strict(in);
    if (magic != "ember-settings" || (version != 1 && version != 2) || !valid(settings)) {
        throw std::runtime_error("Unsupported or invalid settings record");
    }
    return settings;
}

void save_settings(const std::filesystem::path& path, Settings settings) {
    if (!valid(settings)) throw std::runtime_error("Settings outside bounds");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<float>::max_digits10)
        << "ember-settings 2 " << settings.volume << ' ' << settings.exposure << ' ' << settings.antialias
        << ' ' << settings.fullscreen << ' ' << settings.high_contrast << ' ' << settings.timing_assist << '\n';
    store(path,out.str());
}

}
