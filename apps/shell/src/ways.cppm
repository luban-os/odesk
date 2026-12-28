// odesk.shell:ways — where windows are drawn at a moment. The desktop says where each is; the way there is drawn here: from
// where it is seen, with the speed it has, to its place, a function of the time alone. One that comes to be shown grows
// and appears where it is; one that is shown no longer is gone.
export module odesk.shell:ways;

import std;
import hanim.core;
import :desk;

export namespace odesk::shell {

class Ways {
public:
    // The facts, taken at `now` (seconds of the interface's clock).
    void told(const Facts& facts, double now);
    // Every window that is not where it is by the facts, as it is drawn at `now`.
    std::vector<Drawn> at(double now) const;
    // Whether any is under way.
    bool moving(double now) const { return now < still_; }
    // A person who wants no motion: each is where it is at once.
    void less_motion(bool less) { less_ = less; }

private:
    struct Way {
        hanim::Travel corner, across;                  // its top left, and its size
        double        from { 0 }, appears { 0 };       // since when it is shown, and how long it takes to be all there
        bool          shown { false };
    };
    std::map<std::uint64_t, Way> ways_;
    double                       still_ { 0 };
    bool                         less_ { false };
};

}  // namespace odesk::shell
