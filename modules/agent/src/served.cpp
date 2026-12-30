module odesk.agent;

import std;
import openas;
import odesk.core;

namespace odesk::agent {

namespace kernel = meng::agent;

namespace {

// Notes that who asks has read what others wrote: a record that carries such says so (openas 6.8).
class Reading final : public kernel::Session {
public:
    Reading(Oversight& oversight, openas::Actor actor, std::unique_ptr<kernel::Session> within) : oversight_{oversight}, actor_{std::move(actor)}, within_{std::move(within)} {}
    void request(std::string_view line, const kernel::Reply& reply) override {
        within_->request(line, [this, reply](std::string_view record) {
            if (record.contains(R"("content":)")) oversight_.read_of_others(actor_);
            reply(record);
        });
    }
    void poll() override { within_->poll(); }

private:
    Oversight&                       oversight_;
    openas::Actor                    actor_;
    std::unique_ptr<kernel::Session> within_;
};

}  // namespace

struct Served::State {
    Desktop&                         desktop;
    DesktopSubject                   subject;
    InterfaceSubject                 interface;
    bool                             draws { false };
    kernel::SessionOptions           options;
    std::unique_ptr<kernel::Endpoint> endpoint;
};

Served::Served(Oversight& oversight, std::string name, openas::Actor actor, Position position, bool interface, std::optional<kernel::control::Level> level)
    : state_{std::make_unique<State>(oversight.desktop(), DesktopSubject{oversight.desktop(), &oversight}, InterfaceSubject{oversight.desktop()}, interface)} {
    auto&       state = *state_;
    auto&       desktop = state.desktop;
    const auto& books = oversight.books();
    state.options = {.access = oversight.admits(actor, position, level), .actor = std::move(actor), .facts = books.facts, .changes = books.changes, .annotations = books.annotations, .claims = books.claims,
                     .clock = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); },
                     .presence = books.presence, .acts = books.acts, .approvals = books.approvals};
    kernel::EndpointOptions how{.name = std::move(name), .app = "odesk", .interface_name = "opendesk.desktop@0.2",
                                .session = [&state, &oversight](const kernel::Caller&) -> std::unique_ptr<kernel::Session> {
                                    std::vector<kernel::Subject*> all{&state.subject};
                                    if (state.draws) all.push_back(&state.interface);
                                    auto session = std::make_unique<kernel::SubjectSession>(std::move(all), state.options);
                                    return std::make_unique<Reading>(oversight, state.options.actor, std::move(session));
                                },
                                .wake = [&desktop] { desktop.wake(); }};
    state.endpoint = std::make_unique<kernel::Endpoint>(std::move(how));
}
Served::~Served() = default;

std::expected<void, std::string> Served::start() { return state_->endpoint->start(); }
void Served::pump() { state_->endpoint->pump(); }
std::optional<std::chrono::steady_clock::time_point> Served::next() const {
    const auto first = state_->subject.next(), other = state_->interface.next();
    return first && other ? std::min(*first, *other) : first ? first : other;
}
const std::string& Served::name() const { return state_->endpoint->name(); }

}  // namespace odesk::agent
