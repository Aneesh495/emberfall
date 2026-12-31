#include "emberfall/replay.hpp"
#include "emberfall/net.hpp"

#include <thread>
#include <iostream>
#include <sstream>

namespace {
using namespace ember;

class Loopback {
public:
    explicit Loopback(const Campaign& campaign)
        : campaign_(campaign), host_(net::Session::host(0,key,campaign.revision())) {
        connect();
    }

    void enter(unsigned level,const Game& game) {
        const auto previous_epoch = epoch_++;
        level_ = level;
        order_ = jumps_ = uses_ = 0;
        host_->set_epoch(epoch_);
        client_world_ = campaign_.load({level,0,false,level});
        client_->input({previous_epoch,1,0,1,Command{{1,0,0}}});
        poll();
        if (host_->last_input() || host_->remote_command().move!=Vec3{}) {
            throw std::runtime_error("Host accepted input for an old scene epoch");
        }
        sync(game);
    }

    void reconnect(const Game& game) {
        client_.reset();
        for (unsigned i=0; i<300; ++i) poll();
        if (host_->connected() || host_->remote_command().move!=Vec3{}) {
            throw std::runtime_error("Disconnected player retained authoritative movement");
        }
        client_world_ = campaign_.load({level_,0,false,level_});
        connect();
        sync(game);
        ++reconnections_;
    }

    void tick(Game& game, std::array<Command,2> commands) {
        const auto remote = commands[1];
        if (remote.jump) ++jumps_;
        if (remote.interact) ++uses_;
        const net::InputFrame input{epoch_,++order_,jumps_,uses_,remote};
        client_->input(input);
        for (unsigned i=0; i<15 && host_->last_input()!=order_; ++i) {
            poll();
            if (host_->last_input()!=order_) {
                std::this_thread::sleep_for(std::chrono::microseconds(50));
                if ((i+1)%5==0) client_->input(input);
            }
        }
        if (host_->last_input()!=order_) {
            throw std::runtime_error("Input never reached loopback authority at order "+std::to_string(order_)+
                ", last "+std::to_string(host_->last_input())+", rejected "+std::to_string(host_->stats().rejected)+
                ", host "+std::to_string(host_->connected())+", client "+std::to_string(client_->connected()));
        }
        commands[1] = host_->remote_command();
        if (commands[1].interact != remote.interact || commands[1].jump != remote.jump ||
            length(commands[1].move-remote.move) > .001f) throw std::runtime_error("Network input changed meaning");
        game.tick(commands);
        if (!(order_%8) || game.completed()) sync(game);
    }

    unsigned reconnections() const { return reconnections_; }
    std::uint64_t received() const { return host_->stats().received; }

private:
    void poll() {
        now_+=16;
        host_->poll(now_);
        if (client_) client_->poll(now_);
    }

    void connect() {
        order_ = jumps_ = uses_ = 0;
        client_ = net::Session::join("127.0.0.1",host_->port(),key,campaign_.revision());
        for (unsigned i=0; i<100 && (!host_->connected() || !client_->connected()); ++i) {
            poll();
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        if (!host_->connected() || !client_->connected()) throw std::runtime_error("Loopback connection failed");
    }

    void sync(const Game& game) {
        host_->broadcast({epoch_,host_->last_input(),level_,game.snapshot()});
        std::optional<net::ServerFrame> frame;
        for (unsigned i=0; i<15 && !frame; ++i) {
            poll();
            frame = client_->receive();
            if (!frame) std::this_thread::sleep_for(std::chrono::microseconds(50));
        }
        if (!frame || frame->epoch!=epoch_ || frame->level!=level_ || frame->simulation.ticks!=game.ticks() ||
            frame->simulation.completed!=game.completed() || frame->simulation.checkpoint!=game.checkpoint()) {
            throw std::runtime_error("Authoritative state did not arrive intact");
        }
        client_world_->apply_snapshot(frame->simulation);
    }

    static constexpr std::uint64_t key = 319337;
    const Campaign& campaign_;
    unsigned level_{};
    std::unique_ptr<net::Session> host_, client_;
    std::unique_ptr<Game> client_world_;
    std::uint64_t now_{};
    unsigned epoch_{}, order_{}, jumps_{}, uses_{}, reconnections_{};
};

class RoutePlayback {
public:
    RoutePlayback(const Campaign& campaign, Progress progress, bool assist, Loopback* network, const std::filesystem::path& output)
        : campaign_(campaign), world_(campaign.load(progress,assist)),
          tape_{campaign.revision(),progress,{},campaign.level(progress.level).id,assist}, network_(network),
          save_(output/"capstone-host.save") {
        if (network_) {
            initial_reconnects_ = network_->reconnections();
            initial_received_ = network_->received();
            network_->enter(progress.level,*world_);
        }
    }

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
    unsigned reconnects() const { return network_ ? network_->reconnections()-initial_reconnects_ : 0; }
    bool reloaded() const { return reloaded_; }
    std::uint64_t received() const { return network_ ? network_->received()-initial_received_ : 0; }

private:
    void tick(const std::array<Command,2>& commands = {}) {
        if (world_->completed()) return;
        if (tape_.ticks.size() == 12000) throw std::runtime_error("Route tick limit");
        if (network_) {
            if (tape_.level_id=="lantern-reach" && (tape_.ticks.size()==130 || tape_.ticks.size()==1480)) {
                network_->reconnect(*world_);
            }
            network_->tick(*world_,commands);
        } else world_->tick(commands);
        tape_.ticks.push_back({commands,world_->state_hash()});
        for (std::size_t i=0; i<2; ++i) {
            if (length(commands[i].move) > 0 || commands[i].interact || commands[i].jump) ++moves_[i];
        }
        for (auto event : world_->events()) if (event.signal == Signal::fall) ++falls_;
        if (network_ && !reloaded_ && tape_.level_id=="lantern-reach" && world_->checkpoint()) {
            auto progress = tape_.start;
            progress.checkpoint = world_->checkpoint();
            campaign_.save_progress(save_,progress);
            auto restored = campaign_.load(campaign_.read_progress(save_));
            if (restored->checkpoint()!=progress.checkpoint || restored->completed()) {
                throw std::runtime_error("Host reload lost the authoritative checkpoint");
            }
            network_->enter(progress.level,*restored);
            world_ = std::move(restored);
            reloaded_ = true;
        }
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

    const Campaign& campaign_;
    std::unique_ptr<Game> world_;
    Replay tape_;
    Loopback* network_{};
    std::uint64_t initial_received_{};
    unsigned initial_reconnects_{};
    std::filesystem::path save_;
    bool reloaded_{};
    std::array<std::size_t,2> moves_{};
    std::size_t falls_{};
};
}

int main(int argc, char** argv) {
    try {
        using namespace ember;
        if (argc < 4 || argc > 6) {
            throw std::runtime_error("campaign_routes LEVELS ROUTES OUTPUT [LEVEL-ID] [--assist | --loopback]");
        }
        const Campaign campaign(argv[1]);
        const std::filesystem::path routes(argv[2]), output(argv[3]);
        const bool assist = std::string_view(argv[argc-1])=="--assist";
        const bool network = std::string_view(argv[argc-1])=="--loopback";
        const bool single = argc > ((assist || network) ? 5 : 4);
        const unsigned first = single ? campaign.index(argv[4]) : 0;
        const auto end = single ? first+1 : campaign.size();
        std::filesystem::create_directories(output);
        Progress progress{first,0,false,first};
        auto peer = network ? std::make_unique<Loopback>(campaign) : nullptr;
        for (auto i=first; i<end; ++i) {
            if (progress.level!=i || progress.checkpoint || progress.complete) {
                throw std::runtime_error("Campaign transition diverged");
            }
            const auto& id = campaign.level(i).id;
            RoutePlayback route(campaign,progress,assist,peer.get(),output);
            route.run(routes/(id+".route"));
            std::cout << "level=" << id << " ticks=" << route.tape().ticks.size() << " falls=" << route.falls()
                      << " final_hash=" << route.world().state_hash();
            if (network) std::cout << " reconnects=" << route.reconnects() << " network_inputs=" << route.received() << " host_reload=" << route.reloaded();
            std::cout << std::endl;
            if (!network) write_replay(output/(id+".replay"),route.tape());
            progress = campaign.advance(progress,route.world());
        }
        if (!single && !progress.complete) throw std::runtime_error("Campaign ended before the credits");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
