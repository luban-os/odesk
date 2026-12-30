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
constexpr auto kAnswers = std::chrono::minutes{10};       // so long a question about a grant waits for the owner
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
        bool                             read { false };         // what others wrote
    };
    Desktop&                                                    desktop;
    control::Level                                              level;
    std::string                                                 locale;
    Books                                                       books;
    std::vector<Agent>                                          agents;
    std::vector<Given>                                          granted;
    std::uint64_t                                               grants { 0 };
    Terms                                                       terms;
    std::vector<Kind>                                           asked_for;    // kinds the owner was asked about already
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
    Given gives(openas::Grant what, const openas::Actor& by) {
        const auto now = std::chrono::system_clock::now();
        const auto most = std::chrono::floor<std::chrono::seconds>(now + terms.most);
        what.until = std::min(what.until.value_or(most), most);
        const Given given = granted.emplace_back(++grants, std::move(what), openas::short_form(by), now);
        for (auto& agent : agents) give(agent, given);
        return given;
    }
    std::expected<Given, std::string> takes(std::uint64_t number) {
        const auto found = std::ranges::find(granted, number, &Given::number);
        if (found == granted.end()) return std::unexpected(std::format("there is no grant {}", number));
        const Given was = *found;
        granted.erase(found);
        for (auto& agent : agents)
            if (const auto at = agent.given.find(number); at != agent.given.end()) agent.access->revoke(at->second), agent.given.erase(at);
        return was;
    }
    // The owner is asked; what they chose is `then`'s.
    void asks_owner(const openas::Actor& by, GrantQuestion question, std::function<void(Chosen)> then) {
        asked.emplace_back(++last, Asked{.actor = by, .text = std::move(question.text), .why = std::move(question.why), .choices = std::move(question.choices), .until = Clock::now() + kAnswers, .then = std::move(then)});
        desktop.wake();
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
namespace {

// Why nothing came of a question to the owner.
std::unexpected<std::string> refused(const Oversight::Chosen& chosen) {
    if (chosen) return std::unexpected<std::string>("the owner did not say yes");
    return std::unexpected<std::string>(chosen.error() == Oversight::None::stopped ? "the person stopped the agents" : "the owner did not answer yet: ask again when they are there");
}

}  // namespace

bool Oversight::Kind::covers(const openas::Grant& grant) const {
    if (grant.effect > effect || grant.answers || grant.scope.empty()) return false;
    // What stays, and what reaches outside, by its name alone.
    const bool by_name = grant.effect >= openas::Effect::irreversible;
    return std::ranges::all_of(grant.scope, [&](const std::string& verb) {
        if (by_name) return grant.effect == effect && !verb.ends_with('*') && std::ranges::contains(scope, verb);
        return openas::Grant{.actor = grant.actor, .effect = effect, .scope = scope, .places = {}, .until = {}, .runs = {}, .answers = {}}.covers(verb.ends_with(".*") ? std::string_view(verb).substr(0, verb.size() - 1) : std::string_view(verb));
    });
}
std::optional<Oversight::Kind> Oversight::kind_of(std::string_view text) {
    const auto grant = openas::parse_grant(std::format("agent:any={}", text));
    if (!grant || !grant->places.empty() || grant->until || grant->runs || grant->answers) return std::nullopt;
    return Kind{grant->effect, grant->scope};
}
void Oversight::terms(Terms terms) { state_->terms = std::move(terms); }
const Oversight::Terms& Oversight::terms() const { return state_->terms; }
void Oversight::read_of_others(const openas::Actor& actor) {
    if (const auto found = std::ranges::find(state_->agents, actor.name, &State::Agent::name); actor.kind != openas::Kind::person && found != state_->agents.end()) found->read = true;
}

void Oversight::grant(const openas::Actor& by, openas::Grant what, std::string_view why, Then then) {
    auto&      state = *state_;
    const auto position = position_of(by);
    if (position == Position::none) return then(std::unexpected("what others may is said by the desktop's owner, or by its admin as the owner lets them: ask them by `desktop.ask`"));
    if (what.actor.kind != openas::Kind::agent) return then(std::unexpected("a grant is an agent's: `agent:<name>=<effect>@<operations>#<places>`"));
    if (by.kind != openas::Kind::person && what.actor.name == by.name) return then(std::unexpected("nobody says what they may themselves"));
    if (position_of(what.actor) >= position_of(by) && position_of(what.actor) != Position::none) return then(std::unexpected("what whoever looks after this desktop may is its owner's to say"));
    if (position == Position::owner) return then(state.gives(std::move(what), by));
    const bool left = std::ranges::any_of(state.terms.gives, [&](const Kind& each) { return each.covers(what); });
    if (left && !state.agent(by)->read) return then(state.gives(std::move(what), by));
    // The second time a kind is asked about, the owner can leave it to the admin.
    const Kind kind{what.effect, what.scope};
    const bool leaves = !left && kind.covers(what) && std::ranges::contains(state.asked_for, kind);
    if (!std::ranges::contains(state.asked_for, kind)) state.asked_for.push_back(kind);
    auto question = question_of(what, named(by), why, state.terms, false, leaves, state.locale);
    state.asks_owner(by, std::move(question), [this, by, what, kind, leaves, then = std::move(then)](const Chosen& choice) {
        if (!choice || *choice == 0) return then(refused(choice));
        if (leaves && *choice == 1) state_->terms.gives.push_back(kind);
        then(state_->gives(what, {openas::Kind::person, {}, {}}));
    });
}
void Oversight::take_back(const openas::Actor& by, std::uint64_t number, Then then) {
    auto& state = *state_;
    if (position_of(by) == Position::none) return then(std::unexpected("a grant is taken back by the desktop's admin or its owner"));
    const auto found = std::ranges::find(state.granted, number, &Given::number);
    if (found == state.granted.end() || position_of(by) == Position::owner || !found->by.starts_with("person")) return then(state.takes(number));
    // What the owner gave, the admin can say is not wanted any more.
    state.asks_owner(by, question_of(found->grant, named(by), {}, state.terms, true, false, state.locale), [this, number, then = std::move(then)](const Chosen& choice) {
        if (!choice || *choice == 0) return then(refused(choice));
        then(state_->takes(number));
    });
}
const std::vector<Oversight::Given>& Oversight::granted() const { return state_->granted; }
void Oversight::level(const openas::Actor& by, std::string_view name, Level level, std::function<void(std::expected<Level, std::string>)> then) {
    auto& state = *state_;
    if (position_of(by) == Position::none) return then(std::unexpected("how far others go is said by the desktop's admin or its owner: ask them by `desktop.ask`"));
    const auto found = std::ranges::find(state.agents, name, &State::Agent::name);
    if (found == state.agents.end()) return then(std::unexpected(std::format("no agent `{}` works here", name)));
    if (by.kind != openas::Kind::person && name == by.name) return then(std::unexpected("nobody says how far they go themselves"));
    if (found->position != Position::none) return then(std::unexpected("whoever looks after the desktop has no level: whether they do is its owner's to say"));
    const auto sets = [this, name = std::string(name), level] {
        const auto of = std::ranges::find(state_->agents, name, &State::Agent::name);
        const auto was = std::exchange(of->level, level);
        of->access->set_policy(state_->policy(of->position, of->level));
        return was;
    };
    const auto goes = [&](Level one) { return one.value_or(state.level); };
    if (position_of(by) == Position::owner || goes(level) <= std::max(goes(found->level), state.level)) return then(sets());
    state.asks_owner(by, question_of_level(name, control::level_name(*level), named(by), state.locale), [sets, then = std::move(then)](const Chosen& choice) {
        if (!choice || *choice == 0) return then(refused(choice));
        then(sets());
    });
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
    for (auto& each : state_->granted)
        if (each.grant.actor.name == actor.name && each.grant.covers("desktop.request") && each.grant.places.empty() && !each.grant.answers && each.grant.holds_at(now)) most = std::max(most, each.grant.effect), each.used = now;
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
        for (auto& [number, question] : std::exchange(state.asked, {}))
            question.then(std::unexpected(None::stopped));
    }
    (void)tells();
}

void Oversight::said(const Said& what) {
    auto& state = *state_;
    if (what.what != Said::What::answer) {
        const bool stops = what.what == Said::What::stop;
        stop(stops, "person");
        state.books.facts->record({.id = 0, .subject = "desktop", .operation = stops ? "desktop.stop" : "desktop.go_on", .effect = openas::Effect::reversible, .actor = {openas::Kind::person, {}, {}}, .through = {},
                                   .outcome = "done", .text = {}, .request = {}, .at = {}, .basis = "the person's own hand", .seal = {}});
        return;
    }
    if (const auto at = std::ranges::find(state.approvals, what.question, &std::pair<std::uint64_t, std::uint64_t>::first); at != state.approvals.end()) {
        const auto answered = state.books.approvals->answer(at->second, what.choice == 1, "once", "person");
        if (!answered) return;
        state.books.facts->record({.id = 0, .subject = answered->subject, .operation = "approve", .effect = openas::Effect::read, .actor = {openas::Kind::person, {}, {}}, .through = {}, .outcome = "done",
                                   .text = std::format("answered approval {} ({}'s `{}`): {}", answered->id, openas::short_form(answered->actor), answered->operation, what.choice == 1 ? "yes" : "no"),
                                   .request = std::format(R"({{"op":"approve","approval":{},"answer":"{}"}})", answered->id, what.choice == 1 ? "yes" : "no"), .at = {}, .basis = "the person's own hand", .seal = {}});
    } else if (const auto of = std::ranges::find(state.asked, what.question, &std::pair<std::uint64_t, Asked>::first); of != state.asked.end()) {
        const auto question = std::move(of->second);
        state.asked.erase(of);
        if (what.choice < question.choices.size()) question.then(what.choice);
    }
}

std::optional<Clock::time_point> Oversight::look() {
    auto&      state = *state_;
    const auto now = Clock::now();
    for (const auto& what : state.desktop.said()) said(what);
    for (std::size_t at = 0; at < state.asked.size();) {
        if (state.asked[at].second.until > now) {
            ++at;
            continue;
        }
        auto question = std::move(state.asked[at].second);
        state.asked.erase(state.asked.begin() + static_cast<std::ptrdiff_t>(at));
        question.then(std::unexpected(None::unanswered));
    }

    // What was put on record since, said while what it was about is still there; and how the desktop is now.
    const auto        facts = state.desktop.facts();
    std::erase_if(state.look_at, [&](const auto& each) { return each.what.window && std::ranges::none_of(facts.windows, [&](const auto& w) { return w.id == each.what.window; }); });
    const auto        on = std::chrono::system_clock::now();
    const std::size_t before = state.done.size();
    for (const auto& fact : state.books.facts->read({.since = state.read, .limit = State::kKept})) {
        state.read = fact.id;
        if (fact.subject == "interface") continue;
        for (auto& each : state.granted)
            if (fact.actor.kind != openas::Kind::person && each.grant.actor.name == fact.actor.name && each.grant.covers(fact.operation)) each.used = on;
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
    // What nobody used for so long, or is over, is a grant no more.
    std::vector<std::uint64_t> over;
    for (const auto& each : state.granted)
        if (on - each.used >= state.terms.unused || !each.grant.holds_at(std::chrono::floor<std::chrono::seconds>(on))) over.push_back(each.number);
    for (const auto number : over) (void)state.takes(number);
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
