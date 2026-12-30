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
    Running(std::unique_ptr<meng::agent::Session> hears, std::unique_ptr<meng::agent::Session> asks, std::unique_ptr<meng::agent::Session> follows, Home home) : home_{std::move(home)} {
        hears_ = std::jthread{[this, session = std::shared_ptr{std::move(hears)}](std::stop_token ends) { hears_all(*session, ends); }};
        asks_ = std::jthread{[this, session = std::shared_ptr{std::move(asks)}](std::stop_token ends) { asks_all(*session, ends); }};
        follows_ = std::jthread{[this, session = std::shared_ptr{std::move(follows)}](std::stop_token ends) { follows_all(*session, ends); }};
    }
    ~Running() override {
        hears_.request_stop(), asks_.request_stop(), follows_.request_stop();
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

    void follow_pointer(bool places) override {
        {
            const std::lock_guard held{mutex_};
            follow_ = places ? 2 : 1;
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
    void follows_all(meng::agent::Session& session, std::stop_token ends) {
        std::uint64_t version = 0;
        int           by = 0;
        while (!ends.stop_requested()) {
            {
                std::unique_lock held{mutex_};
                rung_.wait(held, [&] { return ends.stop_requested() || follow_; });
                if (ends.stop_requested()) return;
                if (std::exchange(by, follow_) != follow_) version = 0;
            }
            auto       all = std::make_shared<std::vector<std::string>>();
            const auto over = [&] { return !all->empty() && all->back().contains(R"("kind":"result")"); };
            session.request(std::format(R"({{"op":"interface.pointer","most":60,"places":{}{}}})", by == 2, version ? std::format(R"(,"since":{})", version) : std::string{}), [all](std::string_view line) { all->emplace_back(line); });
            while (!over() && !ends.stop_requested()) session.poll();
            const auto said = over() ? answer_of(*all) : Answer{};
            const auto* const next = said.data.get("version");
            if (!said.done || !next) return;                               // the one that hears says what is wrong
            if (std::exchange(version, static_cast<std::uint64_t>(next->as_int())) == version) continue;
            const std::lock_guard held{mutex_};
            if (std::exchange(pointer_, pointer_of(said.data))) continue;  // one that was not taken yet: this one instead
            home_.run([this, alive = std::weak_ptr(alive_), home = home_] {
                if (alive.expired()) return;
                std::optional<PointerNow> now;
                {
                    const std::lock_guard held{mutex_};
                    now = std::exchange(pointer_, std::nullopt);
                }
                if (now && home.pointer) home.pointer(*std::move(now));
            });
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
    int                        follow_ { 0 };                              // 1: what the pointer is, 2: and where
    std::optional<PointerNow>  pointer_;                                   // the last there is, until it is taken
    std::shared_ptr<int>       alive_ { std::make_shared<int>(0) };        // what was sent home before the end finds nobody
    std::jthread               hears_, asks_, follows_;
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

PointerNow pointer_of(const omui::Value& answer) {
    const auto text = [&](std::string_view key) { const auto* const one = answer.get(key); return one ? std::string(one->as_string()) : std::string{}; };
    const auto is = [&](std::string_view key) { const auto* const one = answer.get(key); return one && one->as_bool(); };
    const auto* const scale = answer.get("scale");
    const auto* const at = answer.get("at");
    const bool        there = at && at->list() && at->list()->size() == 2;
    return {.name = text("name"), .pressed = is("pressed"), .sought = is("sought"), .scale = scale ? scale->as_double() : 1, .x = there ? (*at->list())[0].as_double() : 0, .y = there ? (*at->list())[1].as_double() : 0};
}

std::expected<std::unique_ptr<Desk>, std::string> desk_at(std::string endpoint, Home home) {
    auto hears = odesk::asked(endpoint);
    if (!hears) return std::unexpected(hears.error());
    auto asks = odesk::asked(endpoint);
    if (!asks) return std::unexpected(asks.error());
    auto follows = odesk::asked(endpoint);
    if (!follows) return std::unexpected(follows.error());
    return std::make_unique<Running>(*std::move(hears), *std::move(asks), *std::move(follows), std::move(home));
}

}  // namespace odesk::shell
