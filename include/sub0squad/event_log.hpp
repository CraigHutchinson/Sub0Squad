#pragma once
/// @file event_log.hpp
/// A Sub0Canvas store's log that is held in memory (the Store reads it back) and, when given a path, appended to a file as `canvas-events-1` lines: a header,
/// then one `eventJson` per line, the format Sub0Canvas's own file log reads and the viewer follows. It lives here and not in the library because the
/// library does no I/O (its file log is in Sub0Canvas's `app/` by design). Used by the canvas loop's per-attempt store and the daemon's orchestration layer.

#include "sub0canvas/event.hpp"
#include "sub0canvas/store.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace sub0squad {

class FileEventLog final : public sub0canvas::Log
{
public:
    /// `path` empty: memory only. Otherwise the file is truncated and starts with the header naming `document` and the producer.
    FileEventLog(const std::filesystem::path& path, const std::string& document, const std::string& producer)
    {
        if (path.empty()) return;
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        out_.open(path, std::ios::binary | std::ios::trunc);   // this run's events only: the store is rebuilt in memory each run
        if (out_) { out_ << header(document, producer); out_.flush(); }
    }
    /// The first line of a canvas-events-1 file (with its newline). The document name is escaped: it is a workflow or item id today, a user's word tomorrow.
    [[nodiscard]] static std::string header(const std::string& document, const std::string& producer)
    {
        const auto quoted = [](const std::string& text) {
            std::string out = "\"";
            for (const unsigned char c : text) {
                if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
                else if (c < 0x20) out += ' ';
                else out += static_cast<char>(c);
            }
            return out + "\"";
        };
        return "{\"schema\":\"canvas-events-1\",\"document\":" + quoted(document) + ",\"producers\":{\"sub0squad\":" + quoted(producer) + "}}\n";
    }
    void append(const sub0canvas::Event& e) override
    {
        memory_.append(e);
        if (out_) { out_ << sub0canvas::eventJson(e) << '\n'; out_.flush(); }
    }
    [[nodiscard]] std::vector<sub0canvas::Event> since(std::uint64_t from) const override { return memory_.since(from); }
    [[nodiscard]] std::uint64_t size() const override { return memory_.size(); }

private:
    sub0canvas::MemoryLog memory_;
    std::ofstream out_;
};

}  // namespace sub0squad
