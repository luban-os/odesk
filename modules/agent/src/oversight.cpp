module odesk.agent;

import std;
import openas;
import odesk.client;
import odesk.core;

namespace odesk::agent {

namespace kernel = meng::agent;
namespace control = meng::agent::control;
using Clock = std::chrono::steady_clock;

namespace {

constexpr std::array<std::pair<Role, std::string_view>, 4> kRoles{{{Role::ordinary, "ordinary"}, {Role::observer, "observer"}, {Role::admin, "admin"}, {Role::owner, "owner"}}};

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
    std::string                                                 note;
    Clock::time_point                                           noted_until {};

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
void Oversight::saw(const openas::Actor& actor, std::string_view why) {
    state_->books.facts->record({.id = 0, .subject = "desktop", .operation = "desktop.pointed", .effect = openas::Effect::read, .actor = actor, .through = {}, .outcome = "done", .text = std::string(why),
                                 .request = {}, .at = {}, .basis = "its role", .seal = {}});
    if (actor.kind == openas::Kind::person) return;
    state_->note = words_of_look(named(actor), why, state_->locale), state_->noted_until = Clock::now() + std::chrono::seconds{5};
}
void Oversight::ask(Asked question) { state_->asked.emplace_back(++state_->last, std::move(question)); }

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
    state.desktop.logged(state.books.facts->last());

    std::optional<Clock::time_point> next;
    const auto by = [&](Clock::time_point at) { next = next ? std::min(*next, at) : at; };
    for (const auto& [number, question] : state.asked) by(question.until);
    if (now < state.noted_until) by(state.noted_until);
    return next;
}

}  // namespace odesk::agent
