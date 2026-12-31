#include "part_detail.hpp"

#include "sub0canvas/content_id.hpp"
#include "sub0squad/run_store.hpp"

#include <array>
#include <cmath>
#include <numbers>
#include <set>

namespace sub0squad::parts {
namespace fs = std::filesystem;

namespace {
using Object = std::map<std::string, std::string>;

/// Compare the producer's nested JSON values independently of indentation.
Object object(std::string_view text)
{
    Object values;
    fields(text, [&](const auto& key, auto&& v) {
        if (v.type() == simdjson::ondemand::json_type::string) values[key] = json::toString(v);
        else {
            const std::string_view raw = v.raw_json();
            auto& compact = values[key];
            compact.resize(raw.size());
            std::size_t size = 0;
            require(simdjson::minify(raw.data(), raw.size(), compact.data(), size) == simdjson::SUCCESS, "bad mesh metadata");
            compact.resize(size);
        }
    });
    return values;
}

std::vector<double> numbers(const std::string& raw, int rows)
{
    std::vector<double> values;
    json::withObject("{\"value\":" + raw + "}", [&](auto& obj) {
        for (auto entry : obj["value"].get_array()) {
            if (rows == 1) values.push_back(entry.get_double().value());
            else {
                const auto start = values.size();
                for (auto n : entry.get_array()) values.push_back(n.get_double().value());
                require(values.size() == start + 4, "invalid mesh transform row");
            }
        }
    });
    require(values.size() == (rows == 1 ? 3u : 16u), "invalid mesh transform");
    return values;
}

void placement(const Object& contract, const Object& handoff, const Object& adapter)
{
    require(handoff.at("placement") == adapter.at("placement") && handoff.at("orientation") == adapter.at("orientation"),
            "inconsistent placement evidence");
    const auto pose = object(handoff.at("placement"));
    require(pose.at("input") == contract.at("placement"), "placement contract changed");
    const auto spec = object(pose.at("input"));
    const auto t = numbers(spec.at("translation"), 1);
    const auto yaw = std::stod(spec.at("yawDegrees")) * std::numbers::pi / 180;
    const auto scale = std::stod(spec.at("scale"));
    const double c = scale * std::cos(yaw), s = scale * std::sin(yaw);
    const std::array<double, 16> expected{c,0,s,t[0], 0,scale,0,t[1], -s,0,c,t[2], 0,0,0,1};
    const auto actual = numbers(pose.at("matrix"), 4);
    const auto socket = numbers(pose.at("socketMatrix"), 4);
    const auto position = numbers(spec.at("worldSocket"), 1);
    const auto forward = numbers(object(handoff.at("orientation")).at("worldForward"), 1);
    const auto facing = numbers(spec.at("worldForward"), 1);
    // Same export tolerance as the mesh reuse proof.
    for (std::size_t i = 0; i < expected.size(); ++i)
        require(std::abs(actual[i] - expected[i]) <= 2e-5, "invalid placement transform");
    for (int i = 0; i < 3; ++i) {
        require(std::abs(socket[i*4+3] - position[i]) <= 2e-5, "mesh socket moved");
        require(std::abs(forward[i] - facing[i]) <= 2e-5, "mesh facing changed");
    }
}
} // namespace

void attachMesh(PartPackage& part, const fs::path& workflow, const std::string& recipe, const std::string& contract,
                const std::map<std::string, std::string>& scaffold)
{
    const auto store = workflow / "store";
    const auto fixture = object(contract);
    const auto segment = RunStoreWriter::segmentPath(store, "delivery-evidence");
    (void)read(store, segment.lexically_relative(store).generic_string());
    auto loaded = loadRunStoreFiles({segment});
    sub0canvas::Query query;
    query.layers.insert("control");
    std::string manifest;
    std::map<std::string, std::string> files;
    for (const auto* entry : loaded.store.items(query)) {
        if (entry->item.kind != "delivery-evidence" || entry->source != "squad-kit") continue;
        const auto record = object(entry->data);
        const auto& id = record.at("manifestId");
        require(id.size() == 40 && id.find_first_not_of("0123456789abcdef") == id.npos &&
                entry->item.key == "delivery/evidence/" + id && record.at("bundle") == "artefacts/" + id &&
                record.at("manifest") == "artefacts.json", "invalid delivery evidence");
        const auto root = store / "artefacts" / id;
        const auto body = read(root, "artefacts.json");
        require(sub0canvas::contentId(body) == id, "delivery manifest changed");
        const auto info = object(body);
        if (info.at("schema") != "mesh-fixture-artefacts-1" || info.at("status") != "accepted" ||
            info.at("assetId") != fixture.at("assetId")) continue;
        std::map<std::string, std::string> candidate;
        json::withObject(body, [&](auto& obj) {
            for (auto file : obj["files"].get_array()) {
                auto path = json::toString(file["path"]);
                require(!path.contains('/') && path != "artefacts.json" && !candidate.contains(path), "invalid mesh file: " + path);
                auto bytes = read(root, path);
                require(file["bytes"].get_uint64().value() == bytes.size() && json::toString(file["sha256"]) == partDigest(bytes),
                        "mesh integrity failure: " + path);
                candidate.emplace(path, std::move(bytes));
            }
        });
        if (candidate.at("recipe.json") != recipe || candidate.at("fixture.json") != contract) continue;
        require(manifest.empty(), "ambiguous mesh revision");
        manifest = body;
        files = std::move(candidate);
    }
    require(!manifest.empty(), "no retained mesh matches the accepted recipe and test");
    const auto info = object(manifest);
    const auto adapter = object(files.at("adapter-report.json"));
    const auto identity = object(adapter.at("identity"));
    const auto glb = partDigest(files.at("revised.glb"));
    require(adapter.at("status") == "accepted" && identity.at("placeholder") == "false" &&
            identity.at("slotId") == fixture.at("slotId") && identity.at("assetId") == fixture.at("assetId") &&
            identity.at("acceptedGlbSha256") == glb && info.at("acceptedGlbSha256") == glb &&
            object(files.at("browser-report.json")).at("glbSha256") == glb, "mesh delivery identity mismatch");
    placement(fixture, object(info.at("handoff")), adapter);
    require(fixture.at("provenance") == info.at("provenance"), "mesh provenance changed");
    const auto provenance = object(fixture.at("provenance"));
    if (provenance.contains("licence")) {
        const auto& licence = provenance.at("licence");
        require(part.revision.licence == "unspecified" || part.revision.licence == licence, "licence conflicts with mesh provenance");
        part.revision.licence = licence;
    }
    if (provenance.contains("visualBrief")) {
        const auto brief = object(provenance.at("visualBrief"));
        const auto& path = brief.at("path");
        require(!brief.at("revision").empty() && scaffold.contains(path) && partDigest(scaffold.at(path)) == brief.at("sha256"),
                "visual brief no longer matches");
        part.add(path, "reference", scaffold.at(path));
    }
    // Keep the editable deliverable and its evidence. Exclude producer logs and executable instruments.
    require(!files.at("revised.blend").empty() && !files.at("browser-preview.png").empty(), "incomplete mesh delivery");
    part.add("mesh/artefacts.json", "evidence", manifest);
    for (auto& [name, bytes] : files) {
        if (name == "revised.blend") part.add("mesh/" + name, "editable", std::move(bytes));
        else if (name == "revised.glb") part.add("mesh/" + name, "runtime", std::move(bytes));
        else if (name.ends_with(".png")) part.add("mesh/" + name, "preview", std::move(bytes));
        else if (name == "fixture.json" || name == "adapter-report.json" || name == "browser-report.json" || name == "recipe.json")
            part.add("mesh/" + name, "evidence", std::move(bytes));
    }
}
} // namespace sub0squad::parts
