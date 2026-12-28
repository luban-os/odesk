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

std::int64_t seconds(std::chrono::system_clock::time_point at) { return std::chrono::duration_cast<std::chrono::seconds>(at.time_since_epoch()).count(); }
std::string_view named(const openas::Actor& actor) { return actor.kind == openas::Kind::person ? std::string_view{"the person"} : std::string_view{actor.name}; }

}  // namespace

std::string_view name_of(Position position) { return position == Position::owner ? "owner" : position == Position::admin ? "admin" : ""; }

struct Oversight::State {
    struct Agent {
        std::string                      name;
        Position                         position;
        std::shared_ptr<control::Access> access;
        std::optional<control::Level>    level;          // its own; none: every one's
        std::map<std::uint64_t, std::uint64_t> given;    // of what was granted here, its number with that access
    };
    Desktop&                                                    desktop;
    control::Level                                              level;
    std::string                                                 locale;
    Books                                                       books;
    std::vector<Agent>                                          agents;
    std::vector<Given>                                          granted;
    std::uint64_t                                               grants { 0 };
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
    std::shared_ptr<Programs>                                   programs;
    std::filesystem::path                                       folder;
    std::map<std::uint64_t, std::expected<Offered, std::string>> offered;     // by the approval that asks to install it, as it was then

    control::Level level_of(Position position, std::optional<control::Level> own) const { return stopped ? control::Level::observe : position == Position::none ? own.value_or(level) : control::Level::open; }
    // What stays for good is the person's to say, whoever they let go far otherwise.
    control::Policy policy(Position position, std::optional<control::Level> own) const {
        auto out = control::policy_of(level_of(position, own), {});
        if (position == Position::none) out.user.asks = {"desktop.install", "desktop.previous"};
        return out;
    }
    const Agent* agent(const openas::Actor& actor) const {
        const auto found = std::ranges::find(agents, actor.name, &Agent::name);
        return actor.kind == openas::Kind::person || found == agents.end() ? nullptr : &*found;
    }
    void give(Agent& to, const Given& what) const {
        if (what.grant.actor.name == to.name) to.given.emplace(what.number, to.access->give(what.grant));
    }
};

Oversight::Oversight(Desktop& desktop, control::Level level, std::string locale) : state_{std::make_unique<State>(desktop, level, std::move(locale))} {}
Oversight::~Oversight() = default;
const Books& Oversight::books() const { return state_->books; }
Desktop&     Oversight::desktop() const { return state_->desktop; }
void         Oversight::starts(std::shared_ptr<Programs> programs, std::filesystem::path folder) { state_->programs = std::move(programs), state_->folder = std::move(folder); }
Programs*    Oversight::programs() const { return state_->programs.get(); }
const std::filesystem::path& Oversight::folder() const { return state_->folder; }

std::shared_ptr<control::Access> Oversight::admits(const openas::Actor& actor, Position position, std::optional<control::Level> level) {
    if (actor.kind == openas::Kind::person) return access(control::Level::open);
    auto access = std::make_shared<control::Access>(state_->policy(position, level));
    // Whoever looks after the desktop answers what the others are asked about, in the owner's stead; nobody their own.
    if (position != Position::none) (void)access->give({.actor = actor, .effect = openas::Effect::external, .scope = {"*"}, .places = {}, .until = {}, .runs = {}, .answers = "*"});
    auto& here = state_->agents.emplace_back(actor.name, position, access, level);
    for (const auto& each : state_->granted) state_->give(here, each);
    return access;
}
Position Oversight::position_of(const openas::Actor& actor) const {
    if (actor.kind == openas::Kind::person) return Position::owner;
    const auto* const agent = state_->agent(actor);
    return agent ? agent->position : Position::none;
}
std::expected<std::uint64_t, std::string> Oversight::grant(const openas::Actor& by, openas::Grant what) {
    if (position_of(by) == Position::none) return std::unexpected("what others may is said by the desktop's admin or its owner: ask them by `desktop.ask`");
    if (what.actor.kind != openas::Kind::agent) return std::unexpected("a grant is an agent's: `agent:<name>=<effect>@<operations>#<places>`");
    if (by.kind != openas::Kind::person && what.actor.name == by.name) return std::unexpected("nobody says what they may themselves");
    if (position_of(what.actor) >= position_of(by) && position_of(what.actor) != Position::none) return std::unexpected("what whoever looks after this desktop may is its owner's to say");
    const Given& given = state_->granted.emplace_back(++state_->grants, std::move(what), openas::short_form(by));
    for (auto& agent : state_->agents) state_->give(agent, given);
    return given.number;
}
std::expected<Oversight::Given, std::string> Oversight::take_back(const openas::Actor& by, std::uint64_t number) {
    if (position_of(by) == Position::none) return std::unexpected("a grant is taken back by the desktop's admin or its owner");
    const auto found = std::ranges::find(state_->granted, number, &Given::number);
    if (found == state_->granted.end()) return std::unexpected(std::format("there is no grant {}", number));
    if (by.kind != openas::Kind::person && found->by.starts_with("person") && position_of(by) != Position::owner) return std::unexpected("what the owner gave the owner takes back");
    const Given was = *found;
    state_->granted.erase(found);
    for (auto& agent : state_->agents)
        if (const auto at = agent.given.find(number); at != agent.given.end()) agent.access->revoke(at->second), agent.given.erase(at);
    return was;
}
const std::vector<Oversight::Given>& Oversight::granted() const { return state_->granted; }
std::expected<std::optional<control::Level>, std::string> Oversight::level(const openas::Actor& by, std::string_view name, std::optional<control::Level> level) {
    if (position_of(by) == Position::none) return std::unexpected("how far others go is said by the desktop's admin or its owner: ask them by `desktop.ask`");
    const auto found = std::ranges::find(state_->agents, name, &State::Agent::name);
    if (found == state_->agents.end()) return std::unexpected(std::format("no agent `{}` works here", name));
    if (by.kind != openas::Kind::person && name == by.name) return std::unexpected("nobody says how far they go themselves");
    if (found->position != Position::none) return std::unexpected("whoever looks after the desktop has no level: whether they do is its owner's to say");
    const auto was = std::exchange(found->level, level);
    found->access->set_policy(state_->policy(found->position, found->level));
    return was;
}

bool Oversight::may_see(const openas::Actor& actor) const { return position_of(actor) != Position::none; }
// In a program: what every agent may unasked, and more where it was granted for all a program does.
openas::Effect Oversight::most(const openas::Actor& actor) const {
    if (position_of(actor) != Position::none) return state_->stopped && actor.kind != openas::Kind::person ? openas::Effect::read : openas::Effect::external;
    const auto* const agent = state_->agent(actor);
    const auto        level = agent ? state_->level_of(agent->position, agent->level) : control::Level::observe;
    if (state_->stopped) return openas::Effect::read;
    auto       most = level == control::Level::open ? openas::Effect::external : level == control::Level::observe ? openas::Effect::read : openas::Effect::reversible;
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    for (const auto& each : state_->granted)
        if (each.grant.actor.name == actor.name && each.grant.covers("desktop.request") && each.grant.places.empty() && !each.grant.answers && each.grant.holds_at(now)) most = std::max(most, each.grant.effect);
    return most;
}
void Oversight::saw(const openas::Actor& actor, std::string_view why) {
    state_->books.facts->record({.id = 0, .subject = "desktop", .operation = "desktop.pointed", .effect = openas::Effect::read, .actor = actor, .through = {}, .outcome = "done", .text = std::string(why),
                                 .request = {}, .at = {}, .basis = "its position", .seal = {}});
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
std::optional<std::string> Oversight::as_asked(std::uint64_t approval, const std::filesystem::path& file) const {
    const auto known = state_->offered.find(approval);
    const auto now = state_->programs ? state_->programs->offers(file) : std::unexpected(std::string{});
    return known != state_->offered.end() && known->second && now && now->digest == known->second->digest ? std::optional(now->digest) : std::nullopt;
}
void Oversight::ended(std::string_view program) { (void)look_at({.number = 0, .who = {}, .why = words_of_end(program, state_->locale), .window = 0, .at = {}, .stays = false}); }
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
    for (const auto& agent : state.agents) agent.access->set_policy(state.policy(agent.position, agent.level));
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
                                       .request = std::format(R"({{"op":"approve","approval":{},"answer":"{}"}})", answered->id, said.choice == 1 ? "yes" : "no"), .at = {}, .basis = "the person's own hand", .seal = {}});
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
        if (fact.subject == "interface") continue;
        auto request = mlibs::json::Document::parse(fact.request.empty() ? std::string("{}") : fact.request, "request");
        std::string words, of;    // of an answer: whose question it was, "agent:ada"
        if (fact.operation == "approve") {
            const auto asked = request ? state.books.approvals->find(static_cast<std::uint64_t>(request->root()["approval"].integer().value_or(0))) : std::nullopt;
            if (!asked || fact.outcome != "done") continue;
            const bool yes = request->root()["answer"].text() != "no";
            words = words_of_answer(yes, named(asked->actor), question_of(*asked, facts, state.locale).what, state.locale);
            of = std::format(R"(,"of":{},"answer":"{}")", kernel::json_text(openas::short_form(asked->actor)), yes ? "yes" : "no");
            request = mlibs::json::Document::parse(asked->request, "request");
        }
        const auto window = request ? request->root()["window"].integer().value_or(0) : 0;
        if (words.empty()) words = words_of(fact.operation, fact.operation == "desktop.pointed" ? std::format(R"({{"why":{}}})", kernel::json_text(fact.text)) : fact.request, facts, state.locale).value_or(fact.operation);
        state.done.push_back({fact.id, on, std::format(R"({{"number":{},"actor":{},"name":{},"operation":{},"words":{},"content":"title","outcome":{},"done":{},"text":{},"window":{},"at":{}{}}})", fact.id, kernel::json_text(openas::short_form(fact.actor)), kernel::json_text(named(fact.actor)), kernel::json_text(fact.operation),
                                                       kernel::json_text(words), kernel::json_text(fact.outcome), fact.outcome == "done", kernel::json_text(fact.outcome == "done" ? std::string{} : fact.text), window, seconds(on), of)});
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
        auto        question = question_of(each, facts, state.locale);
        if (!read_whole(question)) {
            (void)state.books.approvals->answer(id, false, {}, "the desktop: it is longer than a person is shown whole; ask for it in parts");
            continue;
        }
        says.questions.push_back(std::move(question));
        if (each.operation == "desktop.install" && state.programs) {
            const auto request = mlibs::json::Document::parse(each.request, "request");
            const auto known = state.offered.try_emplace(id, std::unexpected(std::string{}));
            if (known.second) known.first->second = state.programs->offers(path_of(request ? request->root()["file"].text().value_or("") : ""));
            says.questions.back() = question_of(std::move(says.questions.back()), known.first->second, state.locale);
        }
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
