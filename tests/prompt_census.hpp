#pragma once
// Collects every distinct chat message a fake engine (fake_engine.hpp) received, so the census test (test_prompts_census.cpp) can compare what the agents
// SEND with what an earlier build sent. Off unless SUB0SQUAD_PROMPT_CENSUS names a file: the messages are written there, sorted and de-duplicated, when the
// process ends, so thread timing and request order do not matter.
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
        if (!path_) return;
        std::lock_guard<std::mutex> lock(mu_);
        messages_.insert({role, scrubbed(content)});
    }

private:
    /// A scratch directory of a test (this machine's path, a random suffix) is replaced by `<scratch>`, so the census holds no machine paths and does not change between runs.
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
        return text;
    }

    Collector()
    {
        if (const char* p = std::getenv("SUB0SQUAD_PROMPT_CENSUS"); p && *p) path_ = p;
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
    std::mutex mu_;
    std::set<std::pair<std::string, std::string>> messages_;
};

}  // namespace census
