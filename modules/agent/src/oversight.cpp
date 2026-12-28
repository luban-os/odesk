module odesk.agent;

import std;
import mlibs.json;
import openas;
import odesk.client;
import odesk.core;

namespace odesk::agent {

namespace kernel = meng::agent;
namespace control = meng::agent::control;
using Clock = std::chrono::steady_clock;

namespace {

constexpr std::array<std::pair<Role, std::string_view>, 4> kRoles{{{Role::ordinary, "ordinary"}, {Role::observer, "observer"}, {Role::admin, "admin"}, {Role::owner, "owner"}}};

std::int64_t seconds(std::chrono::system_clock::time_point at) { return std::chrono::duration_cast<std::chrono::seconds>(at.time_since_epoch()).count(); }
std::string_view named(const openas::Actor& actor) { return actor.kind == openas::Kind::person ? std::string_view{"the person"} : std::string_view{actor.name}; }

}  // namespace

std::optional<Role> role_named(std::string_view name) {
    const auto found = std::ranges::find(kRoles, name, &std::pair<Role, std::string_view>::second);
    return found == kRoles.end() ? std::nullopt : std::optional{found->first};
}
std::string_view name_of(Role role) { return std::ranges::find(kRoles, role, &std::pair<Role, std::string_view>::first)->second; }

struct Oversight::State {
    struct Agent {
        std::string                      name;
        Role                             role;
        std::shared_ptr<control::Access> access;
    };
    Desktop&                                                    desktop;
    control::Level                                              level;
    std::string                                                 locale;
    Books                                                       books;
    std::vector<Agent>                                          agents;
    std::vector<std::pair<std::uint64_t, Asked>>                asked;
    std::vector<std::pair<std::uint64_t, std::uint64_t>>        approvals;    // by which number, which one is shown
    std::uint64_t                                               last { 0 };
    bool                                                        stopped { false };
    // When each thing on record was done, its words then, and how the desktop was: of the latest.
    struct Done { std::uint64_t number; std::chrono::system_clock::time_point at; std::string line; };
    struct Moment { std::uint64_t version, log; std::chrono::system_clock::time_point at; std::string state; };
    static constexpr std::size_t                                kKept = 300;
    std::deque<Done>                                            done;
    std::deque<Moment>                                          moments;
    std::uint64_t                                               read { 0 };
    std::string                                                 note;
    Clock::time_point                                           noted_until {};
    struct Shown { Facts::LookAt what; Clock::time_point until; };
    std::vector<Shown>                                          look_at;

    control::Policy policy(Role role) const {
        if (stopped || role == Role::observer) return control::policy_of(control::Level::observe, {});
        if (role == Role::admin) return control::policy_of(control::Level::open, {});
        auto of = control::policy_of(role == Role::owner ? control::Level::edit : level, {});
        if (role != Role::owner) return of;
        // It proposes: whatever changes something is asked about, but that everybody stops.
        auto& asks = of.user.asks.emplace();
        for (const auto& entry : desktop_catalog::catalog)
            if (entry.operation.effect != openas::Effect::read && entry.operation.name != "desktop.stop") asks.emplace_back(entry.operation.name);
        return of;
    }
};

Oversight::Oversight(Desktop& desktop, control::Level level, std::string locale) : state_{std::make_unique<State>(desktop, level, std::move(locale))} {}
Oversight::~Oversight() = default;
const Books& Oversight::books() const { return state_->books; }
Desktop&     Oversight::desktop() const { return state_->desktop; }

std::shared_ptr<control::Access> Oversight::admits(const openas::Actor& actor, Role role) {
    if (actor.kind == openas::Kind::person) return access(control::Level::open);
    auto access = std::make_shared<control::Access>(state_->policy(role));
    state_->agents.push_back({actor.name, role, access});
    return access;
}
bool Oversight::may_see(const openas::Actor& actor) const {
    if (actor.kind == openas::Kind::person) return true;
    const auto found = std::ranges::find(state_->agents, actor.name, &State::Agent::name);
    return found != state_->agents.end() && (found->role == Role::admin || found->role == Role::owner);
}
openas::Effect Oversight::most(const openas::Actor& actor) const {
    if (actor.kind == openas::Kind::person) return openas::Effect::external;
    const auto found = std::ranges::find(state_->agents, actor.name, &State::Agent::name);
    if (found == state_->agents.end()) return openas::Effect::read;
    switch (found->role) {
        case Role::admin: return openas::Effect::external;
        case Role::ordinary: return openas::Effect::reversible;
        case Role::observer:
        case Role::owner: return openas::Effect::read;
    }
    return openas::Effect::read;
}
void Oversight::saw(const openas::Actor& actor, std::string_view why) {
    state_->books.facts->record({.id = 0, .subject = "desktop", .operation = "desktop.pointed", .effect = openas::Effect::read, .actor = actor, .through = {}, .outcome = "done", .text = std::string(why),
                                 .request = {}, .at = {}, .basis = "its role", .seal = {}});
    if (actor.kind == openas::Kind::person) return;
    state_->note = words_of_look(named(actor), why, state_->locale), state_->noted_until = Clock::now() + std::chrono::seconds{5};
}
std::uint64_t Oversight::look_at(Facts::LookAt what) {
    auto& all = state_->look_at;
    const auto of_them = [&](const State::Shown& each) { return each.what.who == what.who; };
    if (std::ranges::count_if(all, of_them) >= 3) all.erase(std::ranges::find_if(all, of_them));
    what.number = ++state_->last;
    const auto until = what.stays ? Clock::time_point::max() : Clock::now() + std::chrono::seconds{20};
    all.push_back({std::move(what), until});
    (void)tells();
    return all.back().what.number;
}
bool Oversight::looked(std::uint64_t number) {
    if (std::erase_if(state_->look_at, [&](const auto& each) { return each.what.number == number; }) == 0) return false;
    (void)tells();
    return true;
}
void Oversight::ask(Asked question) { state_->asked.emplace_back(++state_->last, std::move(question)); }

std::string Oversight::log(std::uint64_t since, std::size_t most) const {
    std::string out;
    const auto  after = std::ranges::upper_bound(state_->done, since, {}, &State::Done::number);
    const auto  count = static_cast<std::size_t>(state_->done.end() - after);
    for (const auto& each : std::ranges::subrange(after + static_cast<std::ptrdiff_t>(count > most ? count - most : 0), state_->done.end())) out += (out.empty() ? "" : ",") + each.line;
    return std::format(R"({{"last":{},"log":[{}]}})", state_->read, out);
}
std::string Oversight::past() const {
    std::string out;
    for (const auto& each : state_->moments) out += std::format(R"({}{{"version":{},"at":{},"log":{}}})", out.empty() ? "" : ",", each.version, seconds(each.at), each.log);
    return std::format(R"({{"moments":[{}]}})", out);
}
std::optional<std::string> Oversight::past(std::uint64_t version) const {
    const auto found = std::ranges::find(state_->moments, version, &State::Moment::version);
    return found == state_->moments.end() ? std::nullopt : std::optional{found->state};
}

bool Oversight::stopped() const { return state_->stopped; }
void Oversight::stop(bool stops, std::string_view by) {
    auto& state = *state_;
    state.stopped = stops;
    for (const auto& agent : state.agents) agent.access->set_policy(state.policy(agent.role));
    if (stops) {
        state.books.approvals->stop(by);
        for (auto& [number, question] : std::exchange(state.asked, {})) question.answer.fail(openas::error_code::refused, "the person stopped the agents");
    }
    (void)tells();
}

std::optional<Clock::time_point> Oversight::look() {
    auto&      state = *state_;
    const auto now = Clock::now();
    for (const auto& said : state.desktop.said()) {
        if (said.what != Said::What::answer) {
            const bool stops = said.what == Said::What::stop;
            stop(stops, "person");
            state.books.facts->record({.id = 0, .subject = "desktop", .operation = stops ? "desktop.stop" : "desktop.go_on", .effect = openas::Effect::reversible, .actor = {openas::Kind::person, {}, {}}, .through = {},
                                       .outcome = "done", .text = {}, .request = {}, .at = {}, .basis = "the person's own hand", .seal = {}});
            continue;
        }
        if (const auto at = std::ranges::find(state.approvals, said.question, &std::pair<std::uint64_t, std::uint64_t>::first); at != state.approvals.end()) {
            const auto answered = state.books.approvals->answer(at->second, said.choice == 1, "once", "person");
            if (!answered) continue;
            state.books.facts->record({.id = 0, .subject = answered->subject, .operation = "approve", .effect = openas::Effect::read, .actor = {openas::Kind::person, {}, {}}, .through = {}, .outcome = "done",
                                       .text = std::format("answered approval {} ({}'s `{}`): {}", answered->id, openas::short_form(answered->actor), answered->operation, said.choice == 1 ? "yes" : "no"),
                                       .request = {}, .at = {}, .basis = "the person's own hand", .seal = {}});
        } else if (const auto of = std::ranges::find(state.asked, said.question, &std::pair<std::uint64_t, Asked>::first); of != state.asked.end()) {
            auto& question = of->second;
            question.answer.data(std::format(R"({{"choice":{},"text":{}}})", said.choice, kernel::json_text(question.choices.at(said.choice))));
            question.answer.result();
            state.asked.erase(of);
        }
    }
    std::erase_if(state.asked, [&](auto& each) {
        if (each.second.until > now) return false;
        each.second.answer.data(R"({"unanswered":true})");
        each.second.answer.result();
        return true;
    });

    // What was put on record since, said while what it was about is still there; and how the desktop is now.
    const auto        facts = state.desktop.facts();
    std::erase_if(state.look_at, [&](const auto& each) { return each.what.window && std::ranges::none_of(facts.windows, [&](const auto& w) { return w.id == each.what.window; }); });
    const auto        on = std::chrono::system_clock::now();
    const std::size_t before = state.done.size();
    for (const auto& fact : state.books.facts->read({.since = state.read, .limit = State::kKept})) {
        state.read = fact.id;
        if (fact.subject == "interface" || fact.operation == "approve") continue;
        const auto request = mlibs::json::Document::parse(fact.request.empty() ? std::string("{}") : fact.request, "request");
        const auto window = request ? request->root()["window"].integer().value_or(0) : 0;
        const auto words = words_of(fact.operation, fact.operation == "desktop.pointed" ? std::format(R"({{"why":{}}})", kernel::json_text(fact.text)) : fact.request, facts, state.locale).value_or(fact.operation);
        state.done.push_back({fact.id, on, std::format(R"({{"number":{},"actor":{},"name":{},"operation":{},"words":{},"content":"title","outcome":{},"done":{},"text":{},"window":{},"at":{}}})", fact.id, kernel::json_text(openas::short_form(fact.actor)), kernel::json_text(named(fact.actor)), kernel::json_text(fact.operation),
                                                       kernel::json_text(words), kernel::json_text(fact.outcome), fact.outcome == "done", kernel::json_text(fact.outcome == "done" ? std::string{} : fact.text), window, seconds(on))});
        if (state.done.size() > State::kKept) state.done.pop_front();
    }
    // A moment for each thing done; what follows another within a quarter of a second, as a hand's way does, is one with it.
    if (state.moments.empty() || state.moments.back().version != facts.version) {
        const bool goes_on = !state.moments.empty() && state.done.size() == before && on - state.moments.back().at < std::chrono::milliseconds{250};
        if (goes_on && state.moments.size() > 1) state.moments.pop_back();
        state.moments.push_back({facts.version, state.done.empty() ? 0 : state.done.back().number, on, json(facts)});
        if (state.moments.size() > State::kKept) state.moments.pop_front();
    }
    return tells();
}

// What waits now, in the order it came, and that they work here.
std::optional<Clock::time_point> Oversight::tells() {
    auto&      state = *state_;
    const auto now = Clock::now();
    const auto waiting = state.books.approvals->list({}, true);
    std::erase_if(state.approvals, [&](const auto& each) { return std::ranges::none_of(waiting, [&](const auto& w) { return w.id == each.second; }); });
    for (const auto& each : waiting)
        if (std::ranges::none_of(state.approvals, [&](const auto& known) { return known.second == each.id; })) state.approvals.emplace_back(++state.last, each.id);
    Trusted says{.questions = {}, .agents = static_cast<std::uint32_t>(state.agents.size()), .note = now < state.noted_until ? state.note : std::string{}, .stopped = state.stopped};
    const auto facts = waiting.empty() ? Facts{} : state.desktop.facts();
    for (const auto& [number, id] : state.approvals) {
        const auto& each = *std::ranges::find(waiting, id, &kernel::Approval::id);
        says.questions.push_back(question_of(each, facts, state.locale));
        says.questions.back().number = number;
    }
    for (const auto& [number, question] : state.asked) says.questions.push_back({.number = number, .who = std::string(named(question.actor)), .what = question.text, .why = question.why, .choices = question.choices});
    std::ranges::sort(says.questions, {}, &Question::number);
    state.desktop.trusted(std::move(says));
    state.desktop.logged(state.books.facts->last(), state.books.annotations->revision());
    std::erase_if(state.look_at, [&](const auto& each) { return each.until <= now; });
    state.desktop.look_at(state.look_at | std::views::transform(&State::Shown::what) | std::ranges::to<std::vector>());

    std::optional<Clock::time_point> next;
    const auto by = [&](Clock::time_point at) { next = next ? std::min(*next, at) : at; };
    for (const auto& [number, question] : state.asked) by(question.until);
    if (now < state.noted_until) by(state.noted_until);
    for (const auto& each : state.look_at)
        if (!each.what.stays) by(each.until);
    return next;
}

}  // namespace odesk::agent
