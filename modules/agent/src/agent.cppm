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

// There is one kind of agent; what sets one apart is what it was granted (openas). Two positions there are at a desktop, as in
// the system it is of: its owner, the end of responsibility, who may everything and is asked where nobody else may answer;
// and its admin, who looks after it from day to day: everything but what is the owner's, and what the others may is the
// admin's to say. The owner is the person, unless an agent is named.
enum class Position : std::uint8_t { none, admin, owner };
std::string_view name_of(Position position);    // "" of none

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

// What can be started upon the desktop, as whoever runs it has it: programs of the system's, and applications a person
// installed, which can be gone back from and taken away.
struct Startable {
    std::string name, title, summary;                 // by which it is started; as this person reads it; what it is
    bool        installed { false };
    std::string version, before, publisher;           // of one that is installed; `before`: the version that is kept
};
// What a file would install: whose it is and what it is called, its signature held; and what tells it from any other.
struct Offered {
    std::string name, version, publisher, digest;
};
class Programs {
public:
    virtual ~Programs() = default;
    virtual std::vector<Startable> all() = 0;
    // Started as its person put it there, to come in at this place: whoever asks gives it no words of theirs, and asks it by its
    // own operations once it is there. What tells that it ended, and by which code.
    using Ended = std::function<std::optional<int>()>;
    virtual std::expected<Ended, std::string>     start(std::string_view name, const std::filesystem::path& place) = 0;
    virtual std::expected<Offered, std::string>   offers(const std::filesystem::path& file) = 0;
    // `digest`: of the file a person was asked about ("" none was): another one is not installed.
    virtual std::expected<Startable, std::string> install(const std::filesystem::path& file, const std::optional<std::string>& publisher, std::string_view digest) = 0;
    virtual std::expected<Startable, std::string> previous(std::string_view name) = 0;
    virtual std::expected<void, std::string>      uninstall(std::string_view name) = 0;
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
    std::shared_ptr<meng::agent::control::Access> admits(const openas::Actor& actor, Position position = Position::none, std::optional<meng::agent::control::Level> level = {});
    // How far one goes unasked, in place of the level every one has: `observe` (reads), `propose`, `edit`, `open`. Said by whom
    // `grant` is; none: every one's again. What it was.
    // To let one go further than all the others do is the owner's: the admin's word is a question to them.
    using Level = std::optional<meng::agent::control::Level>;
    void level(const openas::Actor& by, std::string_view agent, Level level, std::function<void(std::expected<Level, std::string>)> then);

    // What an agent may beyond what every one may: given while the desktop runs, never by whom it is for; it ends when it was
    // not used for a while, and at the longest after `most`. A grant is its owner's to give and to take back (openas 5.4). The
    // admin gives without asking what is of a kind the owner once left to them, unless they have read what others wrote: words
    // of others may have asked for it. Everything else that they ask for is one question to the owner. `then` is told what came
    // of it, at once or when the owner has answered.
    struct Given {
        std::uint64_t number { 0 };
        openas::Grant grant;
        std::string   by;
        std::chrono::system_clock::time_point used {};
    };
    using Then = std::function<void(std::expected<Given, std::string>)>;
    void                      grant(const openas::Actor& by, openas::Grant what, std::string_view why, Then then);
    void                      take_back(const openas::Actor& by, std::uint64_t number, Then then);
    const std::vector<Given>& granted() const;
    // A kind of them: an effect, and by which operations; written `reversible@desktop.*`. What is not taken back or reaches
    // outside is named operation by operation.
    struct Kind {
        openas::Effect           effect { openas::Effect::read };
        std::vector<std::string> scope;
        bool operator==(const Kind&) const = default;
        bool covers(const openas::Grant& grant) const;
    };
    static std::optional<Kind> kind_of(std::string_view text);
    struct Terms {
        std::vector<Kind>    gives;                           // left to the admin
        std::chrono::seconds unused { std::chrono::days{7} }, most { std::chrono::days{90} };
    };
    void         terms(Terms terms);
    const Terms& terms() const;
    // Something that others wrote was read by this one.
    void         read_of_others(const openas::Actor& actor);
    Position                                  position_of(const openas::Actor& actor) const;
    const Books& books() const;
    Desktop&     desktop() const;
    // What can be started, and the folder in which each has a place to come in at.
    void         starts(std::shared_ptr<Programs> programs, std::filesystem::path folder);
    Programs*    programs() const;
    const std::filesystem::path& folder() const;

    // A question to the person, and who is told what they chose: which one, or why none.
    enum class None : std::uint8_t { unanswered, stopped };
    using Chosen = std::expected<std::size_t, None>;
    struct Asked {
        openas::Actor                         actor{openas::Kind::agent, {}, {}};
        std::string                           text, why;
        std::vector<std::string>              choices;
        std::chrono::steady_clock::time_point until;
        std::function<void(Chosen)>           then;
    };
    void ask(Asked question);
    void said(const Said& what);                      // by the person's own hand: `look` passes on what the core heard
    bool may_see(const openas::Actor& actor) const;   // what the person points at
    openas::Effect most(const openas::Actor& actor) const;    // what one may do unasked in a program they are brought to
    void saw(const openas::Actor& actor, std::string_view why);
    // What an agent asks the person to look at: shown until somebody has dealt with it, or twenty seconds where it does not
    // stay; of one who asks, the latest three. Its number.
    std::uint64_t look_at(Facts::LookAt what);
    bool          looked(std::uint64_t number);
    // The digest of the file that the question of this approval was about, where it is still the one there: what the person read
    // is what is done.
    std::optional<std::string> as_asked(std::uint64_t approval, const std::filesystem::path& file) const;
    // A program that was started here ended, and not as one ends that is done: the person is told.
    void          ended(std::string_view program);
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
// an agent looked, and that a program ended by itself.
const Phrases& phrases_in(std::string_view locale);
// What a request does, by the names of what it is about; none where there are no words for it. `whole`: nothing it is given is
// shortened.
std::optional<std::string> words_of(std::string_view operation, std::string_view request, const Facts& facts, std::string_view locale, bool whole = false);
// What a grant lets one do, as a question to the owner: by whom it is asked for, and how long it lasts. `takes_back`: whether it
// is to end; `leaves`: with the answer that leaves its kind to the admin.
struct GrantQuestion { std::string text, why; std::vector<std::string> choices; };
GrantQuestion question_of(const openas::Grant& grant, std::string_view by, std::string_view why, const Oversight::Terms& terms, bool takes_back, bool leaves, std::string_view locale);
GrantQuestion question_of_level(std::string_view agent, std::string_view level, std::string_view by, std::string_view locale);
// Whole: a person says yes to nothing they were not shown. One that is longer than they read (`read_whole`) is not put to them.
Question       question_of(const meng::agent::Approval& asked, const Facts& facts, std::string_view locale);
bool           read_whole(const Question& question);
std::string    words_of_look(std::string_view who, std::string_view why, std::string_view locale);
std::string    words_of_end(std::string_view program, std::string_view locale);
// Of an application's file: what it is and who signed it, or why it is none.
Question       question_of(Question asked, const std::expected<Offered, std::string>& file, std::string_view locale);
std::string    words_of_answer(bool yes, std::string_view who, std::string_view what, std::string_view locale);

// The desktop as a subject: its operations, and itself as a tree of what is on it — the workspaces, their windows, those
// free on the plane, the programs — each with its properties and the requests that write them (`tree`, `props`). An address
// (`window/3`) is what a grant, a claim and a remark name it by.
class DesktopSubject final : public meng::agent::Carded<meng::agent::DesignSubject> {
public:
    // Without oversight nobody is asked, and nothing stops: a check's.
    explicit DesktopSubject(Desktop& desktop, Oversight* oversight = nullptr);
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    std::uint64_t state_hash() const override;
    std::vector<meng::agent::Term> terms() const override;
    void poll() override;
    // When one who waits is answered whatever happens; none: nobody waits.
    std::optional<std::chrono::steady_clock::time_point> next() const;

    meng::agent::Facets facets() const noexcept override { return {.operations = true, .structure = true, .properties = true, .reach = true}; }
    std::optional<Place> place_of(const meng::agent::Request& request) const override;
    std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    std::vector<meng::agent::NodeKind> kinds() const override;
    std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;

private:
    struct Waits {
        std::uint64_t                         since { 0 };
        std::chrono::steady_clock::time_point until;
        meng::agent::Answer                   answer;
    };
    // One whose hand is at work in a window (`desktop.input`).
    struct Works {
        std::uint64_t       act { 0 }, version { 0 };
        std::size_t         steps { 0 };
        meng::agent::Answer answer;
    };
    // One that was started and has not come in yet.
    struct Begins {
        std::filesystem::path                 place;
        std::string                           name, title, actor;
        std::vector<std::uint64_t>            were;                    // the programs there were
        std::chrono::steady_clock::time_point until;
        Programs::Ended                       ended;
        meng::agent::Answer                   answer;
    };
    // One that was started here and is upon the desktop; once it is not, its end is looked for a while.
    struct Runs {
        std::uint64_t                         run { 0 };
        std::string                           title;
        Programs::Ended                       ended;
        std::chrono::steady_clock::time_point until {};
    };
    void starts(const Facts& facts, const meng::agent::Request& request, meng::agent::Answer& answer);
    void inputs(const Facts::Window* window, const meng::agent::Request& request, meng::agent::Answer& answer);
    void worked();
    void ends();
    void installs(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer);
    // What passes between one who asks here and a program (`desktop.request`), in the protocol the program speaks.
    struct Conversation {
        struct Asked {
            std::vector<std::string>              records;                 // those that came
            std::chrono::steady_clock::time_point until;
            std::function<void(const Asked&)>     then;                    // all came, or `failed` says why not
            std::string                           failed;
            std::string_view                      code;                    // … in openas's word
            bool                                  over { false };
        };
        std::uint64_t                       run { 0 };
        std::string                         who;
        openas::Effect                      most { openas::Effect::read };
        meng::agent::Exchange               exchange;
        std::shared_ptr<osal::link::End>    end;
        std::unique_ptr<osal::link::Inbox>  inbox;
        std::vector<std::shared_ptr<Asked>> asked;
        std::chrono::steady_clock::time_point used;
    };
    // One request of a program, by whoever `run` and `who` are, with the most they may do there.
    void converses(std::uint64_t run, const std::string& who, openas::Effect most, std::string says, std::function<void(const Conversation::Asked&)> then);
    void requests(std::uint64_t run, std::string_view program, const meng::agent::Request& request, meng::agent::Answer& answer);
    void hears(Conversation& conversation);

    Desktop&                                   desktop_;
    Oversight*                                 oversight_;
    std::vector<Waits>                         waits_;
    std::vector<Works>                         works_;
    std::vector<Begins>                        begins_;
    std::vector<Runs>                          runs_;
    std::uint64_t                              seen_ { 0 };                 // the version at which they were looked at
    std::vector<std::unique_ptr<Conversation>> conversations_;
};
// The desktop's own interface, at the one place it asks (interface.ops.xdef.ts): each frame of the ways it draws.
class InterfaceSubject final : public meng::agent::Carded<meng::agent::Subject> {
public:
    explicit InterfaceSubject(Desktop& desktop);
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    std::uint64_t state_hash() const override;
    void poll() override;
    // When it is to be polled next, though nothing comes.
    std::optional<std::chrono::steady_clock::time_point> next() const;

private:
    struct Waits {
        std::uint64_t                         since { 0 };
        bool                                  places { false };
        std::chrono::steady_clock::time_point until;
        meng::agent::Answer                   answer;
    };
    Desktop&           desktop_;
    std::vector<Waits> waits_;                        // for the pointer to be another
};

// Who may do what: a person all there is; an agent what can be taken back, and it is asked about the rest (magent's
// level `edit`), unless another level is said.
std::shared_ptr<meng::agent::control::Access> access(meng::agent::control::Level level = meng::agent::control::Level::edit);

// Where a running desktop is asked: an endpoint of this user's own, by a name, and whoever asks there is who the place
// says. A desktop has one for its person, and one for each agent it works with.
class Served {
public:
    // `interface`: of the desktop's own interface, whose subject is there too.
    Served(Oversight& oversight, std::string name, openas::Actor actor, Position position = Position::none, bool interface = false, std::optional<meng::agent::control::Level> level = {});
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

namespace odesk::agent {

// A path as a request has it.
std::filesystem::path path_of(std::string_view utf8);

}  // namespace odesk::agent
