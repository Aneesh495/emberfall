#include "emberfall/replay.hpp"

#include <charconv>
#include <iostream>
#include <sstream>

namespace {
using namespace ember;

class RoutePlayback {
public:
    RoutePlayback(const Campaign& campaign, Progress progress, bool assist)
        : world_(campaign.load(progress,assist)),
          tape_{campaign.revision(),progress,{},campaign.level(progress.level).id,assist} {}

    void run(const std::filesystem::path& path) {
        std::istringstream input(read_bounded(path,16'384));
        std::string row;
        unsigned line{};
        bool finish = false;
        while (std::getline(input,row)) {
            ++line;
            if (row.empty() || row.starts_with('#')) continue;
            try {
                if (finish) throw std::runtime_error("Input follows completion check");
                finish = step(row);
            } catch (const std::exception& error) {
                throw std::runtime_error(path.filename().string()+":"+std::to_string(line)+": "+error.what());
            }
        }
        if (!finish || !world_->completed() || !moves_[0] || !moves_[1]) {
            throw std::runtime_error("Route needs both explorers and actual completion");
        }
    }

    const Game& world() const { return *world_; }
    const Replay& tape() const { return tape_; }
    std::size_t falls() const { return falls_; }

private:
    void tick(const std::array<Command,2>& commands = {}) {
        if (world_->completed()) return;
        if (tape_.ticks.size() == 12000) throw std::runtime_error("Route tick limit");
        world_->tick(commands);
        tape_.ticks.push_back({commands,world_->state_hash()});
        for (std::size_t i=0; i<2; ++i) {
            if (length(commands[i].move) > 0 || commands[i].interact || commands[i].jump) ++moves_[i];
        }
        for (auto event : world_->events()) if (event.signal == Signal::fall) ++falls_;
    }

    void walk(unsigned player, Vec3 target) {
        for (unsigned i=0; i<540; ++i) {
            auto delta = target-world_->player(player).body.feet;
            delta.y = 0;
            if (length(delta) < .10f || world_->completed()) return;
            std::array<Command,2> commands{};
            commands.at(player).move = unit(delta)*std::min(1.0f,length(delta)*4.0f);
            tick(commands);
        }
        const auto body = world_->player(player).body;
        throw std::runtime_error("Explorer "+std::to_string(player)+" stalled ("+std::to_string(body.feet.x)+", "+
            std::to_string(body.feet.y)+", "+std::to_string(body.feet.z)+") on "+std::to_string(body.ground)+
            " headed for "+std::to_string(target.x)+", "+std::to_string(target.z));
    }

    bool step(std::string_view row) {
        std::istringstream in{std::string(row)};
        std::string command;
        in >> command;
        if (command=="walk") {
            unsigned player{};
            Vec3 target{};
            if (!(in >> player >> target.x >> target.z) || player>1 || !finite(target)) {
                throw std::runtime_error("Invalid walk command");
            }
            walk(player,target);
        } else if (command=="use" || command=="wait") {
            unsigned player{}, ticks{};
            if (command=="use" && (!(in >> player) || player>1)) throw std::runtime_error("Invalid explorer");
            if (!(in >> ticks) || !ticks || ticks>600) throw std::runtime_error("Invalid tick count");
            for (unsigned i=0; i<ticks; ++i) {
                std::array<Command,2> commands{};
                commands[player].interact = command=="use";
                tick(commands);
            }
        } else if (command=="active" || command=="inactive") {
            SceneId id{};
            if (!(in >> id)) throw std::runtime_error("Invalid device ID");
            const auto snapshot = world_->snapshot();
            const auto device = std::ranges::find(snapshot.devices,id,&DeviceState::id);
            if (device==snapshot.devices.end() || device->state.active!=(command=="active")) {
                std::ostringstream detail;
                detail << "Expected " << command << " device " << id << ", falls " << falls_ << ", players";
                for (const auto& explorer : snapshot.players) {
                    const auto& body = explorer.body;
                    detail << " [" << body.feet.x << ',' << body.feet.y << ',' << body.feet.z << " support " << body.ground << ']';
                }
                detail << ", active";
                for (const auto& record : snapshot.devices) if (record.state.active) detail << ' ' << record.id;
                throw std::runtime_error(detail.str());
            }
        } else if (command!="complete") throw std::runtime_error("Unknown route command: "+command);
        if (in >> std::ws, !in.eof()) throw std::runtime_error("Trailing route input");
        return command=="complete";
    }

    std::unique_ptr<Game> world_;
    Replay tape_;
    std::array<std::size_t,2> moves_{};
    std::size_t falls_{};
};
}

int main(int argc, char** argv) {
    try {
        using namespace ember;
        if (argc < 4 || argc > 6) {
            throw std::runtime_error("campaign_routes LEVELS ROUTES OUTPUT [--assist | LEVEL-ID] [--assist]");
        }
        const Campaign campaign(argv[1]);
        const std::filesystem::path routes(argv[2]), output(argv[3]);
        const bool assist = std::string_view(argv[argc-1])=="--assist";
        const bool single = argc > (assist ? 5 : 4);
        const unsigned first = single ? campaign.index(argv[4]) : 0;
        const auto end = single ? first+1 : campaign.size();
        std::filesystem::create_directories(output);
        Progress progress{first,0,false,first};
        for (auto i=first; i<end; ++i) {
            if (progress.level!=i || progress.checkpoint || progress.complete) {
                throw std::runtime_error("Campaign transition diverged");
            }
            const auto& id = campaign.level(i).id;
            RoutePlayback route(campaign,progress,assist);
            route.run(routes/(id+".route"));
            std::cout << "level=" << id << " ticks=" << route.tape().ticks.size() << " falls=" << route.falls()
                      << " final_hash=" << route.world().state_hash() << std::endl;
            write_replay(output/(id+".replay"),route.tape());
            progress = campaign.advance(progress,route.world());
        }
        if (!single && !progress.complete) throw std::runtime_error("Campaign ended before the credits");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
