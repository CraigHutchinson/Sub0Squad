// Embedded Sub0Canvas viewer shell assets, Squad extension-1 manifest, and Squad bootstrap script (cmake/EmbedText.cmake).
#include "sub0squad/portal.hpp"

#include <string_view>

namespace sub0squad {

namespace portalweb {
extern const char* const kIndexHtml;
extern const char* const kStylesCss;
extern const char* const kLocalSessionJs;
extern const char* const kModelJs;
extern const char* const kBlockReferenceJs;
extern const char* const kFoldModelJs;
extern const char* const kCommandsJs;
extern const char* const kMarkdownJs;
extern const char* const kDemoJs;
extern const char* const kProviderJs;
extern const char* const kExtensionsJs;
extern const char* const kGraphJs;
extern const char* const kViewJs;
extern const char* const kSquadBootJs;
extern const char* const kSquadExtensionJson;
}  // namespace portalweb

const char* portalPage() { return portalweb::kIndexHtml; }

const char* squadExtensionJson() { return portalweb::kSquadExtensionJson; }

const char* squadBootScript() { return portalweb::kSquadBootJs; }

bool portalAsset(std::string_view path, std::string& mimeOut, std::string_view& bodyOut)
{
    auto pick = [&](const char* mime, const char* data) -> bool {
        mimeOut = mime;
        bodyOut = data;
        return true;
    };
    if (path == "/" || path == "/index.html") return pick("text/html; charset=utf-8", portalweb::kIndexHtml);
    if (path == "/src/styles.css") return pick("text/css; charset=utf-8", portalweb::kStylesCss);
    if (path == "/src/local-session.js") return pick("text/javascript; charset=utf-8", portalweb::kLocalSessionJs);
    if (path == "/src/model.js") return pick("text/javascript; charset=utf-8", portalweb::kModelJs);
    if (path == "/src/block-reference.js") return pick("text/javascript; charset=utf-8", portalweb::kBlockReferenceJs);
    if (path == "/src/fold-model.js") return pick("text/javascript; charset=utf-8", portalweb::kFoldModelJs);
    if (path == "/src/commands.js") return pick("text/javascript; charset=utf-8", portalweb::kCommandsJs);
    if (path == "/src/markdown.js") return pick("text/javascript; charset=utf-8", portalweb::kMarkdownJs);
    if (path == "/fixtures/demo.js") return pick("text/javascript; charset=utf-8", portalweb::kDemoJs);
    if (path == "/src/provider.js") return pick("text/javascript; charset=utf-8", portalweb::kProviderJs);
    if (path == "/src/extensions.js") return pick("text/javascript; charset=utf-8", portalweb::kExtensionsJs);
    if (path == "/src/graph.js") return pick("text/javascript; charset=utf-8", portalweb::kGraphJs);
    if (path == "/src/view.js") return pick("text/javascript; charset=utf-8", portalweb::kViewJs);
    if (path == "/src/boot.js") return pick("text/javascript; charset=utf-8", portalweb::kSquadBootJs);
    if (path == "/squad-extension.json") return pick("application/json", portalweb::kSquadExtensionJson);
    return false;
}

}  // namespace sub0squad
