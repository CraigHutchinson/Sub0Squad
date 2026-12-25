#include "sub0squad/attempt_failure.hpp"
#include "json_util.hpp"
#include "sub0platform/file.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

void writeAttemptRecord(const fs::path& attemptDir, const std::string& role, const std::string& kind, const std::string& reason)
{
    const auto escaped = [](const std::string& text) {
        std::string out;
        for (const char c : text) {
            if (c == '"' || c == '\\') { out += '\\'; out += c; }
            else if (c == '\n') out += "\\n";
            else if (static_cast<unsigned char>(c) < 0x20) out += ' ';
            else out += c;
        }
        return out;
    };
    std::string why = reason.substr(0, 700);
    while (!why.empty() && (static_cast<unsigned char>(why.back()) & 0xC0) == 0x80) why.pop_back();   // never cut inside a UTF-8 sequence
    if (!why.empty() && (static_cast<unsigned char>(why.back()) & 0x80) != 0 && why.size() == 700) why.pop_back();
    std::error_code ec;
    fs::create_directories(attemptDir, ec);
    (void)sub0platform::writeFile(attemptDir / "failure.json", "{\"schema\":\"attempt-failure-1\",\"role\":\"" + escaped(role) + "\",\"kind\":\"" + escaped(kind) + "\",\"reason\":\"" + escaped(why) + "\"}\n");
}

}  // namespace

void recordAttemptFailure(const fs::path& attemptDir, const std::string& role, FailureClass kind, const std::string& reason)
{
    writeAttemptRecord(attemptDir, role, std::string{toString(kind)}, reason);
    // An author's class also goes into the running job's `result.json`, which the shim carries into the journal with the job's end: the moves ladder decides from
    // the journal, never from this file (a gate's class is in its own verdict). Outside a job there is nothing to carry it.
    if (role != "agent") return;
    const char* runDir = std::getenv("SUB0SQUAD_RUN_DIR");
    if (!runDir || !*runDir) return;
    const fs::path result = fs::path{runDir} / "result.json";
    std::string text = sub0platform::readFileText(result);
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    const std::string field = "\"failureClass\":\"" + std::string{toString(kind)} + "\"";
    if (text.size() < 2 || text.front() != '{' || text.back() != '}') text = "{" + field + "}";
    else if (text.size() == 2) text = "{" + field + "}";
    else text.insert(text.size() - 1, "," + field);
    (void)sub0platform::writeFile(result, text + "\n");
}

void recordAttemptExit(const fs::path& attemptDir, const std::string& role, const std::string& reason)
{
    writeAttemptRecord(attemptDir, role, "exit", reason);
}

void clearAttemptFailure(const fs::path& attemptDir)
{
    std::error_code ec;
    fs::remove(attemptDir / "failure.json", ec);
}

std::string attemptFailureJson(const fs::path& attemptDir)
{
    std::ifstream in(attemptDir / "failure.json");
    std::stringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    return text;
}

std::string attemptFailureReason(const fs::path& attemptDir)
{
    std::string reason;
    const std::string record = attemptFailureJson(attemptDir);
    if (record.empty()) return reason;
    try {
        json::withObject(record, [&](simdjson::ondemand::object& obj) { for (auto f : obj) if (json::keyOf(f) == "reason") reason = json::toString(f.value()); });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return reason;
}

}  // namespace sub0squad
