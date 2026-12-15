#pragma once
// Collects every distinct chat message a fake engine (fake_engine.hpp) received, so the census test (test_prompts_census.cpp) can compare what the agents
// SEND with what an earlier build sent. Off unless SUB0SQUAD_PROMPT_CENSUS names a file: the messages are written there, sorted and de-duplicated, when the
// process ends, so thread timing and request order do not matter. SUB0SQUAD_PROMPT_CENSUS_ROLES=system keeps only the system messages.
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace census {

class Collector
{
public:
    static Collector& instance()
    {
        static Collector c;
        return c;
    }

    void note(const std::string& role, const std::string& content)
    {
        if (!path_ || (!roles_.empty() && !roles_.contains(role))) return;
        std::lock_guard<std::mutex> lock(mu_);
        messages_.insert({role, scrubbed(content)});
    }

private:
    /// A scratch directory of a test (this machine's path, a random suffix) is replaced by `<scratch>`, and source views by `<view>`, so the census holds no machine paths and
    /// does not change between runs.
    static std::string scrubbed(std::string text)
    {
        const std::string mark = "/s0q-";
        for (std::size_t at = text.find(mark); at != std::string::npos; at = text.find(mark)) {
            std::size_t from = at;
            while (from > 0 && std::string_view{" \t\n()'\"`"}.find(text[from - 1]) == std::string_view::npos) --from;
            std::size_t to = at;
            while (to < text.size() && std::string_view{" \t\n()'\"`"}.find(text[to]) == std::string_view::npos) ++to;
            text.replace(from, to - from, "<scratch>");
        }
        return withoutViews(text);
    }

    /// A numbered source view (`  41| text`) or a fold marker (`... (4 lines folded: 66-69; postfix)`) shows files as they stood when the request was sent, and which sibling
    /// had been written by then depends on thread timing (test_fork): each run of such lines becomes one `<view>` line, so what remains is the authored text around it.
    static bool isViewLine(std::string_view line)
    {
        std::size_t i = line.find_first_not_of(' ');
        if (i == std::string_view::npos) return false;
        if (line.substr(i).starts_with("... (") && line.find(" lines folded") != std::string_view::npos) return true;
        std::size_t digits = i;
        while (digits < line.size() && line[digits] >= '0' && line[digits] <= '9') ++digits;
        return digits > i && digits < line.size() && line[digits] == '|';
    }

    static std::string withoutViews(const std::string& text)
    {
        std::string out;
        bool inView = false;
        for (std::size_t from = 0; from < text.size();) {
            const std::size_t end = text.find('\n', from);
            const std::size_t stop = end == std::string::npos ? text.size() : end;
            const std::string_view line{text.data() + from, stop - from};
            if (isViewLine(line)) {
                if (!inView) out += end == std::string::npos ? "<view>" : "<view>\n";
                inView = true;
            } else {
                inView = false;
                out.append(line);
                if (end != std::string::npos) out += '\n';
            }
            from = end == std::string::npos ? text.size() : end + 1;
        }
        return out;
    }

    Collector()
    {
        if (const char* p = std::getenv("SUB0SQUAD_PROMPT_CENSUS"); p && *p) path_ = p;
        if (const char* r = std::getenv("SUB0SQUAD_PROMPT_CENSUS_ROLES"); r && *r) roles_.insert(r);   // one role: test_fork's user turns depend on thread timing, its system blocks do not
    }
    ~Collector()
    {
        if (!path_) return;
        std::string out;
        for (const auto& [role, content] : messages_) out += "=== MESSAGE " + role + " ===\n" + content + "\n";
        if (std::FILE* f = std::fopen(path_, "wb")) {
            std::fwrite(out.data(), 1, out.size(), f);
            std::fclose(f);
        }
    }
    const char* path_ = nullptr;
    std::set<std::string> roles_;
    std::mutex mu_;
    std::set<std::pair<std::string, std::string>> messages_;
};

}  // namespace census
