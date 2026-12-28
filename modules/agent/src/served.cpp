module odesk.agent;

import std;
import openas;
import odesk.core;

namespace odesk::agent {

namespace kernel = meng::agent;

struct Served::State {
    Desktop&                         desktop;
    DesktopSubject                   subject;
    kernel::SessionOptions           options;
    std::unique_ptr<kernel::Endpoint> endpoint;
};

Served::Served(Desktop& desktop, std::string name, openas::Actor actor, std::shared_ptr<kernel::control::Access> access, Books books)
    : state_{std::make_unique<State>(desktop, DesktopSubject{desktop})} {
    auto& state = *state_;
    state.options = {.access = std::move(access), .actor = std::move(actor), .facts = books.facts, .changes = books.changes, .claims = books.claims,
                     .clock = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); },
                     .presence = books.presence, .acts = books.acts, .approvals = books.approvals};
    kernel::EndpointOptions how{.name = std::move(name), .app = "odesk", .interface_name = "odesk.desktop@0.1",
                                .session = [&state] { return std::make_unique<kernel::SubjectSession>(std::vector<kernel::Subject*>{&state.subject}, state.options); },
                                .wake = [&desktop] { desktop.wake(); }};
    state.endpoint = std::make_unique<kernel::Endpoint>(std::move(how));
}
Served::~Served() = default;

std::expected<void, std::string> Served::start() { return state_->endpoint->start(); }
void Served::pump() { state_->endpoint->pump(); }
const std::string& Served::name() const { return state_->endpoint->name(); }

namespace {

// A conversation with a desktop that runs: lines out, and each line that comes to who asked last.
class Running final : public kernel::Session {
public:
    explicit Running(kernel::Connection to) : to_{std::move(to)} {}
    void request(std::string_view line, const kernel::Reply& reply) override {
        reply_ = reply;
        if (const auto sent = to_.send(line); !sent) gone(sent.error());
    }
    void poll() override {
        for (auto most = std::chrono::milliseconds{20};; most = {}) {
            auto line = to_.receive(most);
            if (!line) return gone(line.error());
            if (!*line) return;
            if (reply_) reply_(**line);
        }
    }

private:
    void gone(std::string_view why) {
        const auto reply = std::exchange(reply_, {});
        if (!reply) return;
        reply(std::format(R"({{"kind":"error","code":"failed","text":{}}})", kernel::json_text(std::format("the desktop is gone: {}", why))));
        reply(R"({"kind":"result","exitCode":1})");
    }
    kernel::Connection to_;
    kernel::Reply      reply_;
};

}  // namespace

std::expected<std::unique_ptr<kernel::Session>, std::string> running(std::string_view name) {
    auto met = kernel::Connection::connect(name);
    if (!met) return std::unexpected(std::format("no desktop runs here (`{}`): start one with `odesk`", name));
    return std::make_unique<Running>(*std::move(met));
}

}  // namespace odesk::agent
