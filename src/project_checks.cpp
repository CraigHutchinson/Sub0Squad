#include "project_checks.hpp"

#include "json_util.hpp"
#include "sub0platform/file.hpp"

#include <algorithm>
#include <cctype>
#include <format>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

/// `text` with every character a report line or a file name cannot hold as `-` (`drop`: left out), `also` allowed too.
[[nodiscard]] std::string plain(std::string_view text, bool drop, std::string_view also = {})
{
    std::string out;
    for (const char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || also.contains(c)) out += c;
        else if (!drop) out += '-';
    }
    return out;
}

}  // namespace

ProjectChecks readProjectChecks(const fs::path& root)
{
    ProjectChecks checks;
    std::error_code ec;
    for (const fs::path& at : {root / "project-checks.json", root / ".." / "project-checks.json"}) {
        if (!fs::is_regular_file(at, ec)) continue;
        bool listed = false;
        try {
            json::withObject(sub0platform::readFileText(at), [&](simdjson::ondemand::object& obj) {
                simdjson::ondemand::array list;
                if (obj["journeys"].get_array().get(list)) return;
                listed = true;
                for (auto item : list) {
                    ProjectJourney journey;
                    simdjson::ondemand::object fields = item.get_object();
                    std::string_view id;
                    if (!fields["id"].get_string().get(id)) journey.id = plain(id, false);
                    if (journey.id.empty()) journey.id = "journey";
                    simdjson::ondemand::array covers;
                    if (!fields["covers"].get_array().get(covers))
                        for (auto one : covers)
                            if (std::string_view name; !one.get_string().get(name)) journey.covers += (journey.covers.empty() ? "" : ",") + plain(name, true);
                    if (bool fresh = true; !fields["freshPage"].get_bool().get(fresh)) journey.fresh = fresh;
                    fields.reset();
                    journey.text = std::string{std::string_view{fields.raw_json()}};
                    checks.journeys.push_back(std::move(journey));
                }
            });
        } catch (const simdjson::simdjson_error& e) {
            checks.journeys.clear();
            checks.fault = std::format("project-checks.json is not JSON: {}", e.what());
            return checks;
        }
        if (!listed) checks.fault = "project-checks.json has no \"journeys\" list";
        return checks;
    }
    return checks;
}

}  // namespace sub0squad
