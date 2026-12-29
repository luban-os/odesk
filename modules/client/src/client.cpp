module odesk.client;

import std;

namespace odesk {

namespace kernel = meng::agent;

namespace {

// A conversation with a desktop that runs: lines out, and each line that comes to who asked last.
class Running final : public kernel::Session {
public:
    explicit Running(kernel::Connection to) : to_{std::move(to)} {}
    void request(std::string_view line, const kernel::Reply& reply) override {
        reply_ = reply;
        if (const auto sent = to_.send(line); !sent) gone(sent.error());
    }
    // Until a line comes, which ends the wait at once, or half a second: whoever waits long is seldom woken.
    void poll() override {
        for (auto most = std::chrono::milliseconds{500};; most = {}) {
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

std::expected<std::unique_ptr<kernel::Session>, std::string> asked(std::string_view name) {
    auto met = kernel::Connection::connect(name);
    if (!met) return std::unexpected(std::format("no desktop runs here (`{}`): start one with `odesk`", name));
    return std::make_unique<Running>(*std::move(met));
}

}  // namespace odesk
