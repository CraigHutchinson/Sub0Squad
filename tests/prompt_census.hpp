#pragma once
// Collects every distinct chat message a fake engine (fake_engine.hpp) received, so the census test (test_prompts_census.cpp) can compare what the agents
// SEND with what an earlier build sent. Off unless SUB0SQUAD_PROMPT_CENSUS names a file: the messages are written there, sorted and de-duplicated, when the
// process ends, so thread timing and request order do not matter.
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>
#include <string>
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
        messages_.insert({role, content});
    }

private:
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
