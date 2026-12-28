module odesk.shell;

import std;
import odesk.client;
import omui.core;

namespace odesk::shell {

namespace {

omui::Value read(std::string_view json) {
    auto value = omui::parse_json(json);
    return value ? *std::move(value) : omui::Value{};
}
Rect rect_of(const omui::Value* at) {
    const auto* const four = at ? at->list() : nullptr;
    return four && four->size() == 4 ? Rect{(*four)[0].as_double(), (*four)[1].as_double(), (*four)[2].as_double(), (*four)[3].as_double()} : Rect{};
}
Answer answer_of(std::span<const std::string> records) {
    Answer out;
    for (const auto& line : records) {
        const auto record = read(line);
        const auto kind = record.get("kind");
        if (kind && kind->as_string() == "result")
            if (const auto* const code = record.get("exitCode")) out.done = code->as_int() == 0;
        if (kind && kind->as_string() == "data")
            if (const auto* const data = record.get("data")) out.data = *data;
        if (kind && kind->as_string() == "error")
            if (const auto* const text = record.get("text")) out.error = std::string(text->as_string());
    }
    return out;
}

class Running final : public Desk {
public:
    Running(std::unique_ptr<meng::agent::Session> hears, std::unique_ptr<meng::agent::Session> asks, Home home) : home_{std::move(home)} {
        hears_ = std::jthread{[this, session = std::shared_ptr{std::move(hears)}](std::stop_token ends) { hears_all(*session, ends); }};
        asks_ = std::jthread{[this, session = std::shared_ptr{std::move(asks)}](std::stop_token ends) { asks_all(*session, ends); }};
    }
    ~Running() override {
        hears_.request_stop(), asks_.request_stop();
        rung_.notify_all();
    }
    void ask(std::string line, std::function<void(const Answer&)> then) override {
        {
            const std::lock_guard held{mutex_};
            lines_.push_back({std::move(line), std::move(then)});
        }
        rung_.notify_all();
    }
    void present(std::uint64_t version, std::vector<Drawn> windows) override {
        std::string line = std::format(R"({{"op":"interface.present","version":{},"windows":[)", version);
        for (bool first = true; const auto& w : windows) line += std::format("{}[{},{:.2f},{:.2f},{:.2f},{:.2f},{:.3f}]", std::exchange(first, false) ? "" : ",", w.window, w.at.x, w.at.y, w.at.width, w.at.height, w.opacity);
        {
            const std::lock_guard held{mutex_};
            drawn_ = line + "]}";
        }
        rung_.notify_all();
    }

private:
    struct Line {
        std::string                        text;
        std::function<void(const Answer&)> then;
    };
    void hears_all(meng::agent::Session& session, std::stop_token ends) {
        for (std::uint64_t version = 0; !ends.stop_requested();) {
            // It waits as long as nothing is other; whoever ends it waits for one look at the connection.
            auto all = std::make_shared<std::vector<std::string>>();
            const auto over = [&] { return !all->empty() && all->back().contains(R"("kind":"result")"); };
            session.request(version ? std::format(R"({{"op":"desktop.wait","since":{},"most":60}})", version) : std::string{R"({"op":"desktop.state"})"}, [all](std::string_view line) { all->emplace_back(line); });
            while (!over() && !ends.stop_requested()) session.poll();
            if (!over()) return;
            const auto said = answer_of(*all);
            if (!said.done) return home_.run([home = home_, why = said.error] { home.gone(why); });
            auto facts = facts_of(said.data);
            if (!facts || facts->version == version) continue;
            version = facts->version;
            home_.run([home = home_, facts = *std::move(facts)]() mutable { home.told(std::move(facts)); });
        }
    }
    void asks_all(meng::agent::Session& session, std::stop_token ends) {
        while (true) {
            Line one;
            {
                std::unique_lock held{mutex_};
                rung_.wait(held, [&] { return ends.stop_requested() || drawn_ || !lines_.empty(); });
                if (ends.stop_requested()) return;
                // Frames first: they are due.
                if (drawn_) one.text = *std::exchange(drawn_, std::nullopt);
                else one = std::move(lines_.front()), lines_.pop_front();
            }
            const auto said = answer_of(meng::agent::answer_to(session, one.text, std::chrono::seconds{10}).records);
            if (one.then) home_.run([then = std::move(one.then), said] { then(said); });
        }
    }

    Home                       home_;
    std::mutex                 mutex_;
    std::condition_variable    rung_;
    std::deque<Line>           lines_;
    std::optional<std::string> drawn_;
    std::jthread               hears_, asks_;
};

}  // namespace

std::optional<Facts> facts_of(omui::Value state) {
    const auto* const version = state.get("version");
    const auto* const windows = state.get("windows");
    if (!version || !windows || !windows->list()) return std::nullopt;
    Facts out{.version = static_cast<std::uint64_t>(version->as_int()), .windows = {}, .all = {}};
    for (const auto& w : *windows->list()) {
        const auto* const id = w.get("window");
        const auto* const shown = w.get("shown");
        const auto* const held = w.get("held");
        if (id) out.windows.push_back({static_cast<std::uint64_t>(id->as_int()), rect_of(w.get("at")), shown && shown->as_bool(), held && held->as_bool()});
    }
    out.all = std::move(state);
    return out;
}

std::expected<std::unique_ptr<Desk>, std::string> desk_at(std::string endpoint, Home home) {
    auto hears = odesk::asked(endpoint);
    if (!hears) return std::unexpected(hears.error());
    auto asks = odesk::asked(endpoint);
    if (!asks) return std::unexpected(asks.error());
    return std::make_unique<Running>(*std::move(hears), *std::move(asks), std::move(home));
}

}  // namespace odesk::shell
