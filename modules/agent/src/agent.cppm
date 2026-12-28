// odesk.agent: the desktop as agents and command lines find it. It is one subject of magent's: `describe` says what it is
// and what can be done, each operation is decided by openas before it runs, and what changed is taken back by the request
// the answer gives. A person's picture and hands are the same core's; nothing here is drawn.
//
//     odesk::agent::DesktopSubject subject{desktop};
//     meng::agent::SubjectSession  session{{&subject}, {.access = odesk::agent::access()}};
//     session.request(R"({"op":"desktop.state"})", reply);
export module odesk.agent;

import std;
export import meng.agent;
export import meng.agent.control;
import openas;
import odesk.core;
import odesk.client;

export namespace odesk::agent {

// Who an agent is to this desktop, as Luban's roles are (R51): what it may do unasked, and what it may see.
//   owner      sees everything and stops anything; what it would change it proposes, and is asked about
//   admin      does everything there is; may see what the person points at
//   ordinary   does what can be taken back, and is asked about the rest
//   observer   reads
enum class Role : std::uint8_t { ordinary, observer, admin, owner };
std::optional<Role> role_named(std::string_view name);
std::string_view    name_of(Role role);

// What everybody who asks a desktop has in common: what was asked, what changed, where each is, what is remarked, who is asked.
struct Books {
    std::shared_ptr<meng::agent::Facts>       facts = std::make_shared<meng::agent::Facts>();
    std::shared_ptr<meng::agent::Changes>     changes = std::make_shared<meng::agent::Changes>();
    std::shared_ptr<meng::agent::Claims>      claims = std::make_shared<meng::agent::Claims>();
    std::shared_ptr<meng::agent::Presence>    presence = std::make_shared<meng::agent::Presence>();
    std::shared_ptr<meng::agent::Acts>        acts = std::make_shared<meng::agent::Acts>();
    std::shared_ptr<meng::agent::Annotations> annotations = std::make_shared<meng::agent::Annotations>();
    std::shared_ptr<meng::agent::Approvals>   approvals = std::make_shared<meng::agent::Approvals>();
};

// The agents of a desktop as its person has them: who may do what, whom they are asked about and answer, and that all of
// them stop at one press. What the person is asked, the core shows and hears (`Desktop::trusted`), never an interface.
class Oversight {
public:
    // `level`: what an ordinary agent may do unasked. `locale`: the person's language, "zh-CN" (English where it is one
    // there are no words in).
    explicit Oversight(Desktop& desktop, meng::agent::control::Level level = meng::agent::control::Level::edit, std::string locale = "en");
    ~Oversight();
    // Who may do what, for one that asks here; a person all there is.
    std::shared_ptr<meng::agent::control::Access> admits(const openas::Actor& actor, Role role = Role::ordinary);
    const Books& books() const;
    Desktop&     desktop() const;

    struct Asked {
        openas::Actor                         actor{openas::Kind::agent, {}, {}};
        std::string                           text, why;
        std::vector<std::string>              choices;
        std::chrono::steady_clock::time_point until;
        meng::agent::Answer                   answer;
    };
    void ask(Asked question);
    bool may_see(const openas::Actor& actor) const;   // what the person points at
    openas::Effect most(const openas::Actor& actor) const;    // what one may do unasked in a program they are brought to
    void saw(const openas::Actor& actor, std::string_view why);
    // What an agent asks the person to look at: shown until somebody has dealt with it, or twenty seconds where it does not
    // stay; of one who asks, the latest three. Its number.
    std::uint64_t look_at(Facts::LookAt what);
    bool          looked(std::uint64_t number);
    void stop(bool stops, std::string_view by);
    bool stopped() const;
    // What was done, in words; the moments that are kept, or one of them: the answers of `desktop.log` and `desktop.past`.
    std::string log(std::uint64_t since, std::size_t most) const;
    std::string past() const;
    std::optional<std::string> past(std::uint64_t version) const;
    // What a person answered is passed on, and what is asked now is shown: called where `Desktop::turn` is, and by the time
    // it says.
    std::optional<std::chrono::steady_clock::time_point> look();

private:
    std::optional<std::chrono::steady_clock::time_point> tells();
    struct State;
    std::unique_ptr<State> state_;
};

// Everything there is, as `desktop.state` answers it.
std::string json(const Facts& facts);

// The desktop's words (words.cpp): those the core says by itself; an agent's request as a question a person decides by; that
// an agent looked.
const Phrases& phrases_in(std::string_view locale);
// What a request does, by the names of what it is about; none where there are no words for it.
std::optional<std::string> words_of(std::string_view operation, std::string_view request, const Facts& facts, std::string_view locale);
Question       question_of(const meng::agent::Approval& asked, const Facts& facts, std::string_view locale);
std::string    words_of_look(std::string_view who, std::string_view why, std::string_view locale);

class DesktopSubject final : public meng::agent::Carded<meng::agent::Subject> {
public:
    // Without oversight nobody is asked, and nothing stops: a check's.
    explicit DesktopSubject(Desktop& desktop, Oversight* oversight = nullptr);
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    std::uint64_t state_hash() const override;
    std::vector<meng::agent::Term> terms() const override;
    void poll() override;
    // When one who waits is answered whatever happens; none: nobody waits.
    std::optional<std::chrono::steady_clock::time_point> next() const;

private:
    struct Waits {
        std::uint64_t                         since { 0 };
        std::chrono::steady_clock::time_point until;
        meng::agent::Answer                   answer;
    };
    // What passes between one who asks here and a program (`desktop.request`), in the protocol the program speaks.
    struct Conversation {
        struct Asked {
            std::uint64_t                         number { 0 };
            std::string                           records;                 // those that came, with commas
            std::chrono::steady_clock::time_point until;
            meng::agent::Answer                   answer;
        };
        std::uint64_t                       run { 0 }, last { 0 };
        std::string                         who, rest;                     // `rest`: of a line that is not whole yet
        std::shared_ptr<osal::link::End>    end;
        std::unique_ptr<osal::link::Inbox>  inbox;
        std::vector<Asked>                  asked;
        std::chrono::steady_clock::time_point used;
    };
    void requests(const Facts::Window& window, const meng::agent::Request& request, meng::agent::Answer& answer);
    void hears(Conversation& conversation);

    Desktop&                                   desktop_;
    Oversight*                                 oversight_;
    std::vector<Waits>                         waits_;
    std::vector<std::unique_ptr<Conversation>> conversations_;
};
// The desktop's own interface, at the one place it asks (interface.ops.xdef.ts): each frame of the ways it draws.
class InterfaceSubject final : public meng::agent::Carded<meng::agent::Subject> {
public:
    explicit InterfaceSubject(Desktop& desktop);
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    std::uint64_t state_hash() const override;

private:
    Desktop& desktop_;
};

// Who may do what: a person all there is; an agent what can be taken back, and it is asked about the rest (magent's
// level `edit`), unless another level is said.
std::shared_ptr<meng::agent::control::Access> access(meng::agent::control::Level level = meng::agent::control::Level::edit);

// Where a running desktop is asked: an endpoint of this user's own, by a name, and whoever asks there is who the place
// says. A desktop has one for its person, and one for each agent it works with.
class Served {
public:
    // `interface`: of the desktop's own interface, whose subject is there too.
    Served(Oversight& oversight, std::string name, openas::Actor actor, Role role = Role::ordinary, bool interface = false);
    ~Served();
    std::expected<void, std::string> start();
    // What has come is answered: called where `Desktop::turn` is, and by the time it says.
    void pump();
    std::optional<std::chrono::steady_clock::time_point> next() const;
    const std::string& name() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace odesk::agent
