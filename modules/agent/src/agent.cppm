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
export import :desktop_catalog;
export import :interface_catalog;

export namespace odesk::agent {

class DesktopSubject final : public meng::agent::Carded<meng::agent::Subject> {
public:
    explicit DesktopSubject(Desktop& desktop);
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
    Desktop&           desktop_;
    std::vector<Waits> waits_;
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

// What everybody who asks a desktop has in common: what was asked, what changed, where each is, and who is asked.
struct Books {
    std::shared_ptr<meng::agent::Facts>     facts = std::make_shared<meng::agent::Facts>();
    std::shared_ptr<meng::agent::Changes>   changes = std::make_shared<meng::agent::Changes>();
    std::shared_ptr<meng::agent::Claims>    claims = std::make_shared<meng::agent::Claims>();
    std::shared_ptr<meng::agent::Presence>  presence = std::make_shared<meng::agent::Presence>();
    std::shared_ptr<meng::agent::Acts>      acts = std::make_shared<meng::agent::Acts>();
    std::shared_ptr<meng::agent::Approvals> approvals = std::make_shared<meng::agent::Approvals>();
};

// Where a running desktop is asked: an endpoint of this user's own, by a name, and whoever asks there is who the place
// says. A desktop has one for its person, and one for each agent it works with.
class Served {
public:
    // `interface`: of the desktop's own interface, whose subject is there too.
    Served(Desktop& desktop, std::string name, openas::Actor actor, std::shared_ptr<meng::agent::control::Access> access, Books books = {}, bool interface = false);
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
