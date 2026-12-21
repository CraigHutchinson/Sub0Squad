// The prompt renderer over a hand-made tree: every tag form, the whitespace rules and every refusal; then the embedded tree itself.
#include "check.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/registry_files.hpp"

#include <algorithm>
#include <cctype>

#include <string>
#include <vector>

using namespace sub0squad;

namespace {

struct Tree
{
    std::vector<std::pair<std::string, std::string>> sources;
    std::vector<EmbeddedFile> files;
    Tree(std::initializer_list<std::pair<const char*, const char*>> in)
    {
        for (const auto& [id, text] : in) sources.emplace_back("prompts/" + std::string{id} + ".md", text);
        for (const auto& [path, text] : sources) files.push_back({path, text});
    }
    [[nodiscard]] std::string render(std::string_view id, const PromptValues& v = {}) const { return renderPrompt(files, id, v); }
};

bool refuses(const Tree& t, std::string_view id, const PromptValues& v = {})
{
    try { (void)t.render(id, v); } catch (const PromptError&) { return true; }
    return false;
}

}  // namespace

int main()
{
    {   // values, the final newline and a literal brace pair
        const Tree t{{"a", "Hello {{name}}.\n"}, {"b", "x\n\n"}, {"c", "{{{{}}x"}};
        CHECK_EQ(t.render("a", {{"name", std::string{"you"}}}), "Hello you.");
        CHECK_EQ(t.render("b"), "x\n");
        CHECK_EQ(t.render("c"), "{{x");
    }
    {   // standalone section lines vanish, inline sections do not
        const Tree t{{"s", "one\n{{#on}}\ntwo\n{{/on}}\nthree\n"}, {"i", "a{{#on}}b{{/on}}c{{^on}}d{{/on}}"}, {"n", "{{! a note }}\nz"}};
        CHECK_EQ(t.render("s", {{"on", true}}), "one\ntwo\nthree");
        CHECK_EQ(t.render("s", {{"on", false}}), "one\nthree");
        CHECK_EQ(t.render("i", {{"on", true}}), "abc");
        CHECK_EQ(t.render("i", {{"on", false}}), "acd");
        CHECK_EQ(t.render("i", {{"on", std::string{"x"}}}), "abc");
        CHECK_EQ(t.render("n"), "z");
    }
    {   // lists: per item, joined, empty
        const Tree t{{"l", "{{#xs}}- {{.}}\n{{/xs}}end"}, {"j", "{{xs/join \", \"}}|{{xs/join \"\\n\"}}"}, {"e", "{{^xs}}none{{/xs}}"}};
        CHECK_EQ(t.render("l", {{"xs", std::vector<std::string>{"a", "b"}}}), "- a\n- b\nend");
        CHECK_EQ(t.render("j", {{"xs", std::vector<std::string>{"a", "b"}}}), "a, b|a\nb");
        CHECK_EQ(t.render("e", {{"xs", std::vector<std::string>{}}}), "none");
    }
    {   // partials share the values; a value only a partial reads still counts as used
        const Tree t{{"outer", "[{{> inner}}]"}, {"inner", "{{v}}"}};
        CHECK_EQ(t.render("outer", {{"v", std::string{"q"}}}), "[q]");
        const auto info = listPrompts(t.files);
        CHECK_EQ(info.size(), static_cast<std::size_t>(2));
        CHECK(info.size() == 2 && info[0].id == "inner" && info[1].id == "outer" && info[1].variables == std::vector<std::string>{"v"});
    }
    {   // refusals
        const Tree t{{"a", "{{v}}"}, {"cycle", "{{> cycle}}"}, {"open", "{{#x}}"}, {"close", "{{/x}}"}, {"bad", "{{v"}, {"dot", "{{.}}"}, {"p", "{{> nowhere}}"}};
        CHECK(refuses(t, "a"));                                                          // a missing value
        CHECK(refuses(t, "a", {{"v", std::string{"x"}}, {"extra", std::string{"y"}}}));   // a value no tag reads
        CHECK(refuses(t, "a", {{"v", true}}));                                           // a flag where text is read
        CHECK(refuses(t, "cycle"));
        CHECK(refuses(t, "open", {{"x", true}}));
        CHECK(refuses(t, "close"));
        CHECK(refuses(t, "bad"));
        CHECK(refuses(t, "dot"));
        CHECK(refuses(t, "p"));
        CHECK(refuses(t, "unknown"));
    }
    {   // the embedded tree: every prompt parses and lists its names
        for (const PromptInfo& info : listPrompts()) CHECK(!info.id.empty());
    }
    {   // The wording lint (docs/proving/prompt-review.md section 3) over every text a model reads from the registry: the prompts, and the kits' texts and
        // manifests (not their helper code). No retired term of docs/architecture/concepts.md, no machine path, no e-mail address or repository URL, and
        // no fixture's domain in a prompt. Private repository names are the pre-push guard's to find: a public test cannot list them.
        const auto lower = [](std::string_view s) {
            std::string out{s};
            std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return out;
        };
        std::size_t texts = 0;
        for (const EmbeddedFile& f : embeddedRegistryFiles()) {
            const std::string path{f.path};
            const bool prompt = path.starts_with("prompts/"), kitText = path.starts_with("kits/") && !path.contains("/files/");
            if (!prompt && !kitText) continue;
            ++texts;
            const std::string text = lower(f.content);
            std::vector<std::string> found;
            for (const char* retired : {"persona", "process-1", "share-70", "testerrule", "card-override", "attempt"})
                if (text.contains(retired)) found.push_back(retired);
            for (const char* machine : {"/home/", "/mnt/", "/users/", "/tmp/", "c:\\", "github.com", "http://", "https://"})
                if (text.contains(machine)) found.push_back(machine);
            for (std::size_t at = text.find('@'); at != std::string::npos; at = text.find('@', at + 1))   // name@host.tld; a kit id's @1 is not one
                if (at > 0 && std::isalnum(static_cast<unsigned char>(text[at - 1])) && text.find('.', at) < text.find_first_of(" \n\t\"'`)", at) && !std::isdigit(static_cast<unsigned char>(text[at + 1])))
                    found.push_back("an e-mail address");
            if (prompt && text.contains("calc")) found.push_back("calc");
            // The edit forms come from the parser (`{{> forms/...}}`, sub0canvas/reply_forms.hpp): a prompt that spells one out drifts from what is read.
            for (const char* copied : {"<a few lines copied exactly", "symbol <function name>", "<the whole function, from its signature"})
                if (prompt && text.contains(copied)) found.push_back(copied);
            // Words of one Kit stay in registry/kits: a prompt that every Kit's workers, planners or reviewers read must not teach web instruments.
            if (path.starts_with("prompts/common/") || path.starts_with("prompts/stance/") || path.starts_with("prompts/planner/") || path.starts_with("prompts/reviewer/") || path.starts_with("prompts/architect/"))
                for (const char* kitWord : {"page.audible", "page.isblank", "elementfrompoint", "globalthis.three", "webgl", "<canvas>", "requestanimationframe", "devicepixelratio", "/dpr", "raf loop"})
                    if (text.contains(kitWord)) found.push_back(kitWord);
            for (const auto& what : found) std::fprintf(stderr, "registry/%s says '%s'\n", path.c_str(), what.c_str());
            CHECK(found.empty());
        }
        CHECK(texts > 30);
    }
    return finish();
}
