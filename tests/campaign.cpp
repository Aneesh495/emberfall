#include "emberfall/campaign.hpp"

#include <stdexcept>
#include <iostream>
#include <unistd.h>

int main(int argc, char** argv) {
    using namespace ember;
    if (argc != 2) throw std::runtime_error("Missing level directory");
    const auto path = std::filesystem::temp_directory_path()/("ember-test-" + std::to_string(getpid()) + ".save");
    const Campaign campaign(argv[1]);
    const auto progress = Progress{1,16,false,1};
    campaign.save_progress(path,progress);
    if (campaign.read_progress(path) != progress) throw std::runtime_error("Save mismatch");
    const auto loaded = campaign.load(progress);
    if (loaded->checkpoint() != 16 || loaded->player(0).body.feet.z != -5) {
        throw std::runtime_error("Checkpoint mismatches save");
    }
    const auto v1 = "ember-progress 1 " + std::string("2116048530116100962") + " 1 16\n";
    write_atomic(path,v1 + std::to_string(fingerprint(v1)) + "\n");
    if (campaign.read_progress(path) != progress) throw std::runtime_error("Save migration mismatch");
    const auto write_fixture = [&](const std::string& payload) {
        write_atomic(path,payload + std::to_string(fingerprint(payload)) + "\n");
    };
    const auto reject = [&] {
        try { (void)campaign.read_progress(path); }
        catch (const std::runtime_error&) { return; }
        throw std::runtime_error("Invalid progress accepted");
    };
    write_fixture("ember-progress 2 2116048530116100962 2 0 1\n");
    const auto first_extension = campaign.read_progress(path);
    if (campaign.size()>Campaign::legacy_levels &&
        first_extension!=Progress{Campaign::legacy_levels,0,false,Campaign::legacy_levels}) {
        throw std::runtime_error("Legacy completion lost opening progress");
    }
    write_fixture("ember-progress 2 2116048530116100963 2 0 1\n");
    reject();
    write_fixture("ember-progress 3 " + std::to_string(campaign.level(1).scene_revision) +
        " prism-gallery 16 aperture 0\n");
    reject();
    write_atomic(path,v1);
    reject();
    if (!campaign.accepts_legacy(2116048530116100962)) throw std::runtime_error("Original index mapping changed");
    try {
        (void)campaign.advance(progress,*loaded);
        throw std::logic_error("Unfinished map advanced campaign");
    } catch (const std::runtime_error&) {}
    if (campaign.size()>Campaign::legacy_levels) {
        const auto modern = campaign.index("counterbalance");
        auto room = campaign.load({modern,0,false,modern});
        auto state = room->snapshot();
        const auto crate = std::ranges::find_if(state.devices,[&](const auto& device) {
            return campaign.scene(modern)->nodes.at(device.id).kind==Kind::crate;
        });
        if (crate==state.devices.end()) throw std::runtime_error("Counterbalance crate missing");
        const auto id = crate->id;
        const auto origin = crate->position;
        crate->position.x += .45f;
        room->apply_snapshot(state);
        const auto first = room->player(0);
        room->restore_checkpoint(0);
        const auto reset = room->snapshot();
        const auto restored = std::ranges::find(reset.devices,id,&DeviceState::id);
        if (restored==reset.devices.end() || restored->position!=origin || room->player(0).body.feet!=first.body.feet) {
            throw std::runtime_error("Checkpoint reset did not restore entry mechanics");
        }
    }
    const Settings settings{0.4f,1.3f,true,false,true};
    save_settings(path,settings);
    if (read_settings(path) != settings) throw std::runtime_error("Settings mismatch");
    std::filesystem::remove(path);
}
