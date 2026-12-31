// A plan too large to be read at once, as the requests that judge it: folded, then in parts.
#include "ask_context.hpp"
#include "planner_impl.hpp"
#include "sub0squad/division.hpp"

#include "sub0squad/design.hpp"
#include "sub0squad/failure_class.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/planner.hpp"
#include "sub0squad/prompts.hpp"

#include <algorithm>
#include <format>
#include <limits>
#include <map>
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

/// Identifiers (len >= 3) appearing in `text`, used to match calls from shown items against unlisted items' contracts.
std::set<std::string> identifiersIn(std::string_view text)
{
    std::set<std::string> out;
    const auto isWord = [](unsigned char c) { return std::isalnum(c) || c == '_'; };
    for (std::size_t i = 0; i < text.size();) {
        if (!std::isalpha(static_cast<unsigned char>(text[i])) && text[i] != '_') { ++i; continue; }
        std::size_t j = i + 1;
        while (j < text.size() && isWord(static_cast<unsigned char>(text[j]))) ++j;
        if (j - i >= 3) out.emplace(text.substr(i, j - i));
        i = j;
    }
    return out;
}

/// Clauses (lines or sentences) of `contract` that define or describe an export symbol called by `wanted`.
/// Bounded per listed item so an index stays compact while showing every called export's contract line.
std::string calledContractLines(std::string_view contract, const std::set<std::string>& wanted)
{
    if (contract.empty() || wanted.empty()) return {};
    constexpr std::size_t kMaxPerItem = 1200;
    std::string out;
    const auto isWord = [](unsigned char c) { return std::isalnum(c) || c == '_'; };
    const auto addClause = [&](std::string_view clause) {
        while (!clause.empty() && (clause.front() == ' ' || clause.front() == '\t' || clause.front() == '\r')) clause.remove_prefix(1);
        while (!clause.empty() && (clause.back() == ' ' || clause.back() == '\t' || clause.back() == '\r')) clause.remove_suffix(1);
        if (clause.empty()) return;
        // Match a code symbol named in `wanted` (a call `foo(`, backticked `` `foo` ``, or declared identifier `export ... foo`).
        bool hits = false;
        for (std::size_t i = 0; i < clause.size() && !hits;) {
            if (!std::isalpha(static_cast<unsigned char>(clause[i])) && clause[i] != '_') { ++i; continue; }
            std::size_t j = i + 1;
            while (j < clause.size() && isWord(static_cast<unsigned char>(clause[j]))) ++j;
            if (j - i >= 3) {
                const bool callLike = (j < clause.size() && clause[j] == '(') || (i > 0 && clause[i - 1] == '`' && j < clause.size() && clause[j] == '`');
                if (callLike && wanted.contains(std::string{clause.substr(i, j - i)})) hits = true;
            }
            i = j;
        }
        if (!hits) return;
        if (out.size() + clause.size() + 14 > kMaxPerItem) return;
        out += "  contract: ";
        out += clause;
        out += "\n";
    };
    std::size_t lineFrom = 0;
    while (lineFrom < contract.size()) {
        const std::size_t nl = contract.find('\n', lineFrom);
        const std::string_view line = nl == std::string_view::npos ? contract.substr(lineFrom) : contract.substr(lineFrom, nl - lineFrom);
        if (line.size() > 260) {
            for (const std::string& s : sentences(std::string{line})) addClause(s);
        } else {
            addClause(line);
        }
        if (nl == std::string_view::npos) break;
        lineFrom = nl + 1;
    }
    return out;
}

std::string indexOf(const Plan& plan, const std::vector<const WorkItem*>& shown)
{
    std::set<std::string> wanted;
    std::set<std::string> shownDeps;
    std::set<std::string> shownFiles;
    for (const WorkItem* item : shown) {
        for (const std::string& dep : item->deps) shownDeps.insert(dep);
        for (const std::string& f : item->files) shownFiles.insert(f);
        for (const std::string& id : identifiersIn(item->card.contract)) wanted.insert(id);
        for (const std::string& ex : item->card.examples)
            for (const std::string& id : identifiersIn(ex)) wanted.insert(id);
        for (const std::string& ac : item->card.acceptance)
            for (const std::string& id : identifiersIn(ac)) wanted.insert(id);
    }
    for (const PlanFile& stub : plan.scaffold)
        if (shownFiles.contains(stub.path))
            for (const std::string& id : identifiersIn(stub.content)) wanted.insert(id);
    std::string out;
    for (const WorkItem& item : plan.items) {
        if (std::ranges::any_of(shown, [&](const WorkItem* at) { return at->id == item.id; })) continue;
        const auto list = [](const std::vector<std::string>& of) {
            std::string all;
            for (const std::string& one : of) all += (all.empty() ? "" : ", ") + one;
            return all;
        };
        out += "- " + item.id + " | " + list(item.files) + " | " + list(item.deps) + "\n";
        if (!item.id.starts_with("test-") && (shownDeps.contains(item.id) || !item.card.contract.empty()))
            out += calledContractLines(item.card.contract, wanted);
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

/// `packed`, the parts `pack` made of `units`, as `count` parts of near one size, or as many as there are undivided groups: a full part beside a nearly empty one is read less evenly and is
/// closer to the limit than it need be. `weigh` says what a unit adds to a request. Parts that then do not fit are left as they were.
std::vector<Unit> balanced(std::vector<Unit> packed, std::size_t count, const std::vector<Unit>& units, const std::function<bool(const Unit&)>& fits, const std::function<double(const Unit&)>& weigh)
{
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
    count = std::max(packed.size(), std::min(count, whole.size()));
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

/// Which part of a review shows what a finding is about: the one with the full cards of `module`, or the wiring part with its contract; no module: the first of those.
/// `skip` is true when no part of this review shows the card(s) the finding is about, so no part is asked `PRIOR` for it.
struct Evidence
{
    bool skip = false;
    bool cards = false;
    std::string module = {};
};

/// Full cards where the finding is about one module, about a test card, about card-only fields, or quotes what a wiring part leaves out; the wiring part where it is
/// about how modules, or the plan, fit together (tennis-haiku-full-3: a wiring part was asked of acceptance lines and test cards, and answered that they were not shown).
Evidence evidenceOf(const PlanFinding& finding, const Plan& plan, const Plan& bare, const std::vector<const WorkItem*>& wired, const std::vector<const WorkItem*>& carded, bool wiring)
{
    const auto among = [](const std::vector<const WorkItem*>& items, const std::string& module) {
        return std::ranges::any_of(items, [&](const WorkItem* item) { return moduleOf(item->id) == module; });
    };
    const auto hasTarget = [&](const std::vector<const WorkItem*>& items, const std::string& module) {
        if (!among(items, module)) return false;
        if (plan.find(finding.item) && module == moduleOf(finding.item))
            return std::ranges::any_of(items, [&](const WorkItem* item) { return item->id == finding.item; });
        return true;
    };
    std::vector<std::string> all, target, named;   // `target`: what it is filed on; `named`: target followed by modules named in text
    for (const WorkItem& item : plan.items)
        if (const std::string module = moduleOf(item.id); !std::ranges::contains(all, module)) all.push_back(module);
    const auto addTarget = [&](std::size_t at) {
        if (!std::ranges::contains(target, all[at])) target.push_back(all[at]);
        if (!std::ranges::contains(named, all[at])) named.push_back(all[at]);
    };
    const auto addNamed = [&](std::size_t at) { if (!std::ranges::contains(named, all[at])) named.push_back(all[at]); };
    std::ranges::for_each(leavesForFinding(finding.item, all), addTarget);
    std::ranges::for_each(leavesNamed(finding.text, all), addNamed);
    if (named.empty()) {
        if (onBrief(finding) || finding.item.empty() || finding.item == "plan") return {.skip = false, .cards = !wiring, .module = {}};
        return {.skip = true};
    }

    std::string left;   // the module whose words, which only its full cards have, it quotes
    for (const std::string& quoted : quotesIn(finding.text))
        for (const std::string& module : named) {
            const bool full = cardSays(plan, "dev-" + module, quoted) || cardSays(plan, "test-" + module, quoted);
            if (left.empty() && full && !std::ranges::any_of(wired, [&](const WorkItem* item) { return cardSays(bare, item->id, quoted); })) left = module;
        }
    const bool ofTests = finding.item.starts_with("test-") && std::ranges::none_of(wired, [&](const WorkItem* item) { return item->id == finding.item; });
    const bool cardOnly = finding.category == "example" || finding.category == "testability" || finding.category == "polish";
    if (left.empty() && (!wiring || ofTests || cardOnly || named.size() == 1)) left = named.front();
    if (!left.empty()) {
        if (hasTarget(carded, left)) return {.skip = false, .cards = true, .module = left};
        return {.skip = true};
    }
    const auto shown = std::ranges::find_if(named, [&](const std::string& module) { return hasTarget(wired, module); });
    if (shown == named.end()) return {.skip = true};
    return {.skip = false, .cards = false, .module = *shown};
}

}  // namespace

std::expected<std::vector<ReviewPart>, std::string> reviewParts(const Plan& plan, const std::string& design, const std::vector<PlanFinding>* prior, bool wiring,
                                                                const ReviewWriter& write, const std::set<std::string>& only, bool small)
{
    const auto judged = [&](const WorkItem& item) { return only.empty() || only.contains(moduleOf(item.id)); };
    if (!only.empty()) {
        const Plan compact = folded(plan);
        std::vector<const WorkItem*> shown;
        for (const WorkItem& item : compact.items)
            if (judged(item)) shown.push_back(&item);
        std::vector<PlanFinding> shownPrior;
        if (prior) {
            std::vector<std::string> all;
            for (const WorkItem& item : compact.items)
                if (const std::string m = moduleOf(item.id); !std::ranges::contains(all, m)) all.push_back(m);
            for (const PlanFinding& f : *prior) {
                const auto target = leavesForFinding(f.item, all);
                const auto mentioned = leavesNamed(f.text, all);
                if (target.empty() && mentioned.empty()) {
                    if (onBrief(f) || f.item.empty() || f.item == "plan") shownPrior.push_back(f);
                    continue;
                }
                const bool targetShown = !target.empty() && std::ranges::all_of(target, [&](std::size_t idx) { return only.contains(all[idx]); });
                const bool mentionedShown = target.empty() && std::ranges::any_of(mentioned, [&](std::size_t idx) { return only.contains(all[idx]); });
                if (targetShown || mentionedShown) shownPrior.push_back(f);
            }
        }
        ReviewText text = write(partOf(compact, shown), designOf(design, plan, only), prior ? &shownPrior : nullptr, renderPrompt("reviewer/plan-changed", {{"index", indexOf(plan, shown)}}));
        if (text.over == 0 && text.overStep == 0) return std::vector<ReviewPart>{{"changed", std::move(text)}};
    }
    ReviewText whole = write(plan, design, prior, {});
    const auto cheap = [](const ReviewText& text) { return text.over == 0 && text.overStep == 0; };
    if (only.empty() && cheap(whole)) return std::vector<ReviewPart>{{"", std::move(whole)}};
    const Plan compact = folded(plan);
    ReviewText one = write(compact, design, prior, {});
    if (only.empty() && cheap(one)) return std::vector<ReviewPart>{{"", std::move(one)}};
    const bool stepped = whole.overStep > 0;   // the engine has a price step, and the plan passes it

    // The wiring parts: every contract and dependency, with no test card whose developer card is there.
    Plan bare = compact;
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
    for (const WorkItem& item : compact.items)
        if (judged(item)) carded.push_back(&item);

    // What was open before is put to one part, one that shows what it is about: a part asked about words it is not shown can only say so.
    std::vector<Evidence> about;
    for (std::size_t i = 0; prior && i < prior->size(); ++i) about.push_back(evidenceOf((*prior)[i], compact, bare, wired, carded, wiring));
    const auto priorOf = [&](const Unit& shown, bool isWiring, bool first) {
        std::vector<PlanFinding> out;
        for (std::size_t i = 0; i < about.size(); ++i) {
            const auto& [skip, cards, module] = about[i];
            if (skip || cards == isWiring) continue;
            const PlanFinding& f = (*prior)[i];
            const bool exactItem = compact.find(f.item) != nullptr && module == moduleOf(f.item);
            const bool match = module.empty()
                ? first
                : std::ranges::any_of(shown, [&](const WorkItem* item) { return moduleOf(item->id) == module && (!exactItem || item->id == f.item); });
            if (match) out.push_back(f);
        }
        return out;
    };

    std::vector<ReviewPart> out;
    const auto add = [&](const Plan& of, const std::vector<const WorkItem*>& items, bool isWiring) -> std::expected<void, std::string> {
        const std::string what = renderPrompt(isWiring ? "reviewer/plan-slice-wiring" : "reviewer/plan-slice-cards");
        const auto text = [&](const Unit& shown, bool first) {
            std::set<std::string> ofShown;
            if (!isWiring)
                for (const WorkItem* item : shown) ofShown.insert(moduleOf(item->id));
            const std::vector<PlanFinding> open = priorOf(shown, isWiring, first);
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
        const std::size_t count = parts->size() * (small && !isWiring ? 2 : 1);
        if (stepped || count > parts->size()) {
            const auto fits = stepped ? std::function<bool(const Unit&)>{fitsCheap} : fitsWindow;
            const auto sizeOf = [&, first = out.empty()](const Unit& shown) { return static_cast<double>(text(shown, first).tokens); };
            *parts = balanced(std::move(*parts), count, units, fits, [&, none = sizeOf({})](const Unit& shown) { return sizeOf(shown) - none; });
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
    if (done) done = add(compact, carded, false);
    if (stepped && (!done || std::ranges::none_of(out, [&](const ReviewPart& part) { return cheap(part.text); }))) {   // the parts would save nothing
        if (whole.over == 0) return std::vector<ReviewPart>{{"", std::move(whole)}};
        if (one.over == 0) return std::vector<ReviewPart>{{"", std::move(one)}};
    }
    if (!done) return std::unexpected(done.error());
    return out;
}

std::set<std::string> modulesToReview(const Plan& reviewed, const Plan& now, const std::vector<std::string>& named)
{
    std::set<std::string> all, seeds;
    for (const WorkItem& item : now.items) all.insert(moduleOf(item.id));
    for (const std::string& id : named)
        if (const std::string module = moduleSlug(id); all.contains(module)) seeds.insert(module);
    for (const std::string& module : all)
        if (PlanFindings::cardsOf(reviewed, module) != PlanFindings::cardsOf(now, module)) seeds.insert(module);
    std::map<std::string, std::set<std::string>> deps, users, neighbors;
    for (const WorkItem& item : now.items) {
        const std::string from = moduleOf(item.id);
        for (const std::string& dep : item.deps) {
            const std::string to = moduleOf(dep);
            if (from == to || !all.contains(to)) continue;
            deps[from].insert(to);
            users[to].insert(from);
            neighbors[from].insert(to);
            neighbors[to].insert(from);
        }
    }
    // Integrator hubs (e.g. app-main / app-boot) touch most of the graph: include the hub itself without exploding all of its dependencies into every partial slice.
    const auto isHub = [&](const std::string& m) {
        const std::size_t deg = neighbors[m].size();
        return (all.size() >= 6 && deg * 2 >= all.size()) || (all.size() >= 4 && deg + 1 >= all.size());
    };
    std::set<std::string> out = seeds;
    for (const std::string& s : seeds) {
        if (isHub(s)) continue;
        for (const std::string& d : deps[s]) out.insert(d);
        for (const std::string& u : users[s]) out.insert(u);
    }
    return seeds.empty() || out == all ? std::set<std::string>{} : out;
}

PlanReading readingOf(const PlanningRun& run, const Plan& plan, std::string system, int round)
{
    PlanReading out{.system = std::move(system)};
    if (!run.context.everyRoleAsks()) return out;
    out.desk.emplace(agent::ContextScope::open(run.dir, &plan, {.role = agent::ContextRole::planReviewer, .pass = round}), *run.runStore, run.storeDir);
    out.system += "\n" + agent::howToAsk(out.desk->scope());
    return out;
}

Judgement judge(agent::ModelCalls& model, EngineProfile engine, const std::string& system, const std::vector<ReviewPart>& parts, const agent::ModelCall& call,
                int& totalCalls, int maxTokens, int timeoutSec, agent::ContextDesk* desk)
{
    Judgement out;
    out.sliced = parts.size() > 1;
    bool unjudged = false, revise = false;
    for (std::size_t i = 0; i < parts.size() && !unjudged; ++i) {
        std::vector<ChatMessage> msgs{{"system", system}, {"user", parts[i].text.user}};
        if (desk) desk->forget();   // one part is not shown what another asked for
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
            agent::ContextCall asked{.engine = engine,
                                     .call = std::move(one),
                                     .timeoutSec = timeoutSec,
                                     .limit = [&](const std::vector<ChatMessage>& messages) { return longReplyBudget(engine, messages, maxTokens).tokens; },
                                     .then = "Now give your review.",
                                     .answers = [](std::string_view text) { return text.contains("VERDICT:") || text.contains("FINDING |"); }};
            const auto reply = agent::askWithContext(model, desk, msgs, asked);
            if (!reply) {
                out.failure = reply.error();
                out.refused = providerStop(reply.error()) == FailureClass::providerRefused;
                if (engine.leavesMachine()) break;   // the engine client has asked a hosted engine again already
                continue;
            }
            said = planReviewReply(model, asked.call, *reply);
            if (said.verdict == "none") out.unjudged.push_back(model.requestName(engine, msgs, asked.lastLimit));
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
