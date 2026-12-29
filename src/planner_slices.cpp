// A plan too large to be read at once, as the requests that judge it: folded, then in parts.
#include "planner_impl.hpp"
#include "sub0squad/division.hpp"

#include "sub0squad/design.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/planner.hpp"
#include "sub0squad/prompts.hpp"

#include <algorithm>
#include <format>
#include <limits>
#include <print>
#include <set>
#include <sstream>

namespace sub0squad::planning {
namespace {

/// The module an item is of: its id without the role.
std::string moduleOf(std::string_view id)
{
    for (const std::string_view role : {"dev-", "test-"})
        if (id.starts_with(role)) return std::string{id.substr(role.size())};
    return std::string{id};
}

/// The top-level module group of a module: the first two words of its name (`app-ui` of `app-ui-hud`).
std::string groupOf(const std::string& module)
{
    const auto first = module.find('-');
    return first == std::string::npos ? module : module.substr(0, module.find('-', first + 1));
}

std::vector<std::string> sentences(const std::string& text)
{
    std::vector<std::string> out;
    for (std::size_t from = 0; from < text.size();) {
        const std::size_t end = text.find(". ", from);
        const std::size_t to = end == std::string::npos ? text.size() : end + 2;
        out.push_back(text.substr(from, to - from));
        from = to;
    }
    return out;
}

/// The sentences of `of` that `in` does not hold.
std::string missingFrom(const std::string& of, const std::string& in)
{
    std::string out;
    for (const std::string& s : sentences(of))
        if (!in.contains(s.substr(0, s.find_last_not_of(". ") + 1))) out += s;
    return out;
}

/// The plan with what a test card shares with its developer card said once. Nothing is lost: what differs is written out.
Plan folded(Plan plan)
{
    for (WorkItem& test : plan.items) {
        if (!test.id.starts_with("test-")) continue;
        const WorkItem* dev = plan.find("dev-" + moduleOf(test.id));
        if (!dev) continue;
        const std::string same = "the same as `" + dev->id + "`'s";
        if (!test.card.context.empty() && test.card.context == dev->card.context) test.card.context = same;
        if (!test.card.examples.empty() && test.card.examples == dev->card.examples) test.card.examples = {same};
        const std::string& mine = test.card.contract;
        const std::string& theirs = dev->card.contract;
        if (mine.empty()) continue;
        const std::string only = missingFrom(mine, theirs), lacks = missingFrom(theirs, mine);
        if (mine == testsContract(*dev, test.files.empty() ? std::string{} : test.files.front())) { test.card.contract = same; continue; }
        std::string said = same;
        if (!only.empty()) said += "; this card also says: " + only;
        if (!lacks.empty()) said += "; this card does not say: " + lacks;
        if (said.size() < mine.size()) test.card.contract = std::move(said);
    }
    return plan;
}

/// `plan` with `items` alone, and the stubs of their files.
Plan partOf(const Plan& plan, const std::vector<const WorkItem*>& items)
{
    Plan part = plan;
    part.items.clear();
    for (const WorkItem* item : items) part.items.push_back(*item);
    std::erase_if(part.scaffold, [&](const PlanFile& file) {
        return std::ranges::none_of(items, [&](const WorkItem* item) { return std::ranges::find(item->files, file.path) != item->files.end(); });
    });
    return part;
}

/// `design` without the sections of the plan's modules that are not among `modules`: each of those is read in the part that holds its cards.
std::string designOf(const std::string& design, const Plan& plan, const std::set<std::string>& modules)
{
    std::set<std::string> all;
    for (const WorkItem& item : plan.items) all.insert(moduleOf(item.id));
    std::string out;
    bool kept = true;
    std::istringstream in(design);
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with("## ")) {
            const std::string slug = moduleSlug(line.substr(3, line.find_first_of(" \r", 3) - 3));
            kept = !all.contains(slug) || modules.contains(slug);
        }
        if (kept) out += line + "\n";
    }
    return out;
}

std::string indexOf(const Plan& plan, const std::vector<const WorkItem*>& shown)
{
    std::string out;
    for (const WorkItem& item : plan.items) {
        if (std::ranges::any_of(shown, [&](const WorkItem* at) { return at->id == item.id; })) continue;
        const auto list = [](const std::vector<std::string>& of) {
            std::string all;
            for (const std::string& one : of) all += (all.empty() ? "" : ", ") + one;
            return all;
        };
        out += "- " + item.id + " | " + list(item.files) + " | " + list(item.deps) + "\n";
    }
    return out;
}

/// The items of one module, which are judged together.
using Unit = std::vector<const WorkItem*>;

std::vector<Unit> unitsOf(const std::vector<const WorkItem*>& items)
{
    std::vector<Unit> units;
    for (const WorkItem* item : items) {
        const auto at = std::ranges::find_if(units, [&](const Unit& u) { return moduleOf(u.front()->id) == moduleOf(item->id); });
        if (at == units.end()) units.push_back({item});
        else at->push_back(item);
    }
    std::ranges::stable_sort(units, {}, [](const Unit& u) { return groupOf(moduleOf(u.front()->id)); });
    return units;
}

/// `units` in as few parts as `fits` allows, a module group kept together where it fits one. Fails on a module that fits none.
std::expected<std::vector<Unit>, std::string> pack(const std::vector<Unit>& units, const std::function<bool(const Unit&)>& fits)
{
    std::vector<Unit> parts;
    Unit held;
    const auto with = [](Unit of, const Unit& more) {
        of.insert(of.end(), more.begin(), more.end());
        return of;
    };
    for (std::size_t from = 0; from < units.size();) {
        std::size_t to = from;
        Unit group;
        while (to < units.size() && groupOf(moduleOf(units[to].front()->id)) == groupOf(moduleOf(units[from].front()->id))) group = with(std::move(group), units[to++]);
        if (fits(with(held, group))) held = with(std::move(held), group);
        else if (!held.empty() && fits(group)) {
            parts.push_back(std::move(held));
            held = std::move(group);
        } else {
            for (std::size_t i = from; i < to; ++i) {
                if (!fits(with(held, units[i]))) {
                    if (!held.empty()) parts.push_back(std::move(held));
                    held.clear();
                    if (!fits(units[i])) return std::unexpected(std::format("the cards of `{}` alone do not fit the reviewer's window", moduleOf(units[i].front()->id)));
                }
                held = with(std::move(held), units[i]);
            }
        }
        from = to;
    }
    if (!held.empty()) parts.push_back(std::move(held));
    return parts;
}

/// `packed`, the parts `pack` made of `units`, as the same number of parts of near one size: a full part beside a nearly empty one is read less evenly and is
/// closer to the limit than it need be. `weigh` says what a unit adds to a request. Parts that then do not fit are left as they were.
std::vector<Unit> balanced(std::vector<Unit> packed, const std::vector<Unit>& units, const std::function<bool(const Unit&)>& fits, const std::function<double(const Unit&)>& weigh)
{
    const std::size_t count = packed.size();
    if (count < 2) return packed;
    std::vector<Unit> whole;   // what is not divided: a module group that fits a part, else each of its modules
    for (std::size_t from = 0; from < units.size();) {
        std::size_t to = from;
        Unit group;
        while (to < units.size() && groupOf(moduleOf(units[to].front()->id)) == groupOf(moduleOf(units[from].front()->id))) {
            group.insert(group.end(), units[to].begin(), units[to].end());
            ++to;
        }
        if (fits(group)) whole.push_back(std::move(group));
        else whole.insert(whole.end(), units.begin() + static_cast<std::ptrdiff_t>(from), units.begin() + static_cast<std::ptrdiff_t>(to));
        from = to;
    }
    std::vector<double> upTo{0};
    for (const Unit& one : whole) upTo.push_back(upTo.back() + weigh(one));
    // The least sum of squares over the ways to cut the list, in its order, into `count` parts: `least[i]` is that of its first i, `cut` where the last part began.
    const std::size_t n = whole.size();
    std::vector<double> least(n + 1, std::numeric_limits<double>::infinity());
    least[0] = 0;
    std::vector<std::vector<std::size_t>> cut(count, std::vector<std::size_t>(n + 1, 0));
    for (std::size_t part = 0; part < count; ++part) {
        std::vector<double> next(n + 1, std::numeric_limits<double>::infinity());
        for (std::size_t to = part + 1; to <= n; ++to)
            for (std::size_t from = part; from < to; ++from) {
                const double size = upTo[to] - upTo[from], sum = least[from] + size * size;
                if (sum < next[to]) { next[to] = sum; cut[part][to] = from; }
            }
        least = std::move(next);
    }
    std::vector<Unit> out(count);
    for (std::size_t part = count, to = n; part-- > 0;) {
        const std::size_t from = cut[part][to];
        for (std::size_t i = from; i < to; ++i) out[part].insert(out[part].end(), whole[i].begin(), whole[i].end());
        to = from;
    }
    return std::ranges::all_of(out, [&](const Unit& part) { return !part.empty() && fits(part); }) ? out : packed;
}

}  // namespace

std::expected<std::vector<ReviewPart>, std::string> reviewParts(const Plan& plan, const std::string& design, const std::vector<PlanFinding>* prior, bool wiring,
                                                                const ReviewWriter& write)
{
    ReviewText whole = write(plan, design, prior, {});
    const auto cheap = [](const ReviewText& text) { return text.over == 0 && text.overStep == 0; };
    if (cheap(whole)) return std::vector<ReviewPart>{{"", std::move(whole)}};
    const Plan small = folded(plan);
    ReviewText one = write(small, design, prior, {});
    if (cheap(one)) return std::vector<ReviewPart>{{"", std::move(one)}};
    const bool stepped = whole.overStep > 0;   // the engine has a price step, and the plan passes it

    // What was open before is put to the part with the full cards it names; the first wiring part, which reads across items, is put all of it.
    std::vector<std::string> modules;
    for (const WorkItem& item : plan.items) modules.push_back(moduleOf(item.id));
    const auto priorOf = [&](const Unit& shown) {
        std::vector<PlanFinding> out;
        for (std::size_t i = 0; prior && i < prior->size(); ++i) {
            const std::vector<std::size_t> named = leavesForFinding((*prior)[i].item, modules);
            const bool here = std::ranges::any_of(named, [&](std::size_t at) {
                return std::ranges::any_of(shown, [&](const WorkItem* item) { return moduleOf(item->id) == modules[at]; });
            });
            if (here) out.push_back((*prior)[i]);
        }
        return out;
    };

    // The wiring parts: every contract and dependency, with no test card whose developer card is there.
    Plan bare = small;
    for (WorkItem& item : bare.items) {
        item.card.context.clear();
        item.card.acceptance.clear();
        item.card.examples.clear();
        item.card.notes.clear();
        item.card.include.clear();
    }
    std::vector<const WorkItem*> wired, carded;
    for (const WorkItem& item : bare.items)
        if (!(item.id.starts_with("test-") && bare.find("dev-" + moduleOf(item.id)))) wired.push_back(&item);
    for (const WorkItem& item : small.items) carded.push_back(&item);

    std::vector<ReviewPart> out;
    const auto add = [&](const Plan& of, const std::vector<const WorkItem*>& items, bool isWiring) -> std::expected<void, std::string> {
        const std::string what = renderPrompt(isWiring ? "reviewer/plan-slice-wiring" : "reviewer/plan-slice-cards");
        const auto text = [&](const Unit& shown, bool first) {
            std::set<std::string> ofShown;
            if (!isWiring)
                for (const WorkItem* item : shown) ofShown.insert(moduleOf(item->id));
            const std::vector<PlanFinding> open = !isWiring ? priorOf(shown) : first && prior ? *prior : std::vector<PlanFinding>{};
            return write(partOf(of, shown), designOf(design, plan, ofShown), &open, renderPrompt("reviewer/plan-slice", {{"what", what}, {"index", indexOf(plan, shown)}}));
        };
        const auto fitsWindow = [&, first = out.empty()](const Unit& shown) { return text(shown, first).over == 0; };
        const auto fitsCheap = [&, first = out.empty()](const Unit& shown) { return cheap(text(shown, first)); };
        std::vector<Unit> units = unitsOf(items), dear;   // `dear`: past the step however it is read, so read together
        if (stepped) {
            const auto from = std::ranges::stable_partition(units, fitsCheap);
            dear.assign(from.begin(), from.end());
            units.erase(from.begin(), from.end());
        }
        auto parts = pack(units, stepped ? std::function<bool(const Unit&)>{fitsCheap} : fitsWindow);
        if (!parts) return std::unexpected(parts.error());
        if (stepped) {
            const auto sizeOf = [&, first = out.empty()](const Unit& shown) { return static_cast<double>(text(shown, first).tokens); };
            *parts = balanced(std::move(*parts), units, fitsCheap, [&, none = sizeOf({})](const Unit& shown) { return sizeOf(shown) - none; });
            const auto rest = pack(dear, fitsWindow);
            if (!rest) return std::unexpected(rest.error());
            parts->insert(parts->end(), rest->begin(), rest->end());
        }
        for (const Unit& shown : *parts) {
            out.push_back({std::format("{} part {}", isWiring ? "wiring" : "cards", out.size() + 1), text(shown, out.empty())});
        }
        return {};
    };
    std::expected<void, std::string> done;
    if (wiring) done = add(bare, wired, true);
    if (done) done = add(small, carded, false);
    if (stepped && (!done || std::ranges::none_of(out, [&](const ReviewPart& part) { return cheap(part.text); }))) {   // the parts would save nothing
        if (whole.over == 0) return std::vector<ReviewPart>{{"", std::move(whole)}};
        if (one.over == 0) return std::vector<ReviewPart>{{"", std::move(one)}};
    }
    if (!done) return std::unexpected(done.error());
    return out;
}

Judgement judge(agent::ModelCalls& model, EngineProfile engine, const std::string& system, const std::vector<ReviewPart>& parts, const agent::ModelCall& call,
                int& totalCalls, int maxTokens, int timeoutSec)
{
    Judgement out;
    out.sliced = parts.size() > 1;
    bool unjudged = false, revise = false;
    for (std::size_t i = 0; i < parts.size() && !unjudged; ++i) {
        const std::vector<ChatMessage> msgs{{"system", system}, {"user", parts[i].text.user}};
        // One part of several is asked twice before the whole review is given up: the parts already judged are not paid for again.
        const int tries = out.sliced ? 2 : 1;
        PlanReply said;
        for (int attempt = 0; attempt < tries && said.verdict == "none" && !out.refused; ++attempt) {
            agent::ModelCall one = call;
            if (out.sliced) {
                one.key += "/s" + std::to_string(i + 1) + (attempt ? "/again" : "");
                one.title += " " + parts[i].name;
            }
            if (i > 0 || attempt > 0) one.turn = ++totalCalls;
            if (attempt > 0) engine = inBrief(std::move(engine));
            const int limit = longReplyBudget(engine, msgs, maxTokens).tokens;
            const auto reply = model.ask(engine, msgs, one, limit, timeoutSec);
            if (!reply) {
                out.failure = reply.error();
                out.refused = providerRefusedRequest(reply.error());
                if (engine.leavesMachine()) break;   // the engine client has asked a hosted engine again already
                continue;
            }
            said = planReviewReply(model, one, *reply);
            if (said.verdict == "none") out.unjudged.push_back(model.requestName(engine, msgs, limit));
            out.answered = true;
            out.raw += (out.sliced ? "## " + parts[i].name + "\n" : std::string{}) + reply->content + (out.sliced ? "\n" : "");
            out.said.dropped.insert(out.said.dropped.end(), said.dropped.begin(), said.dropped.end());
            out.said.answers.insert(out.said.answers.end(), said.answers.begin(), said.answers.end());
        }
        // Two parts may find one thing (possibly worded slightly differently); what one part says twice is left as it is said, as for a whole plan.
        const auto sevRank = [](std::string_view s) { return s == "blocking" ? 3 : s == "major" ? 2 : s == "minor" ? 1 : 0; };
        const std::size_t earlierCount = out.said.findings.size();
        for (PlanFinding& f : said.findings) {
            auto dup = std::find_if(out.said.findings.begin(), out.said.findings.begin() + static_cast<std::ptrdiff_t>(earlierCount), [&](const PlanFinding& had) {
                return had.item == f.item && (had.text == f.text || (had.category == f.category && sameMatter(had.text, f.text)));
            });
            if (dup == out.said.findings.begin() + static_cast<std::ptrdiff_t>(earlierCount)) out.said.findings.push_back(std::move(f));
            else if (sevRank(f.severity) > sevRank(dup->severity)) *dup = std::move(f);
        }
        unjudged = said.verdict == "none";
        revise = revise || said.verdict == "revise";
        out.said.whole = out.said.whole && said.whole;
    }
    out.said.verdict = unjudged || parts.empty() ? "none" : revise ? "revise" : "accept";
    return out;
}

}  // namespace sub0squad::planning
