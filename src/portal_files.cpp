// The portal's view of a workflow's files (portal_impl.hpp): read only, and never outside the sandbox.
#include "portal_impl.hpp"
#include "portal_provider.hpp"

namespace sub0squad::portal {

// ---- workflow packages: files of a workflow's sandbox, read only ----------------------------------------------------------------
std::string sandboxOf(const std::string& state, const std::string& wf)
{
    for (const WorkflowSource& source : workflowSourcesFromState(state)) if (source.id == wf) return source.sandbox.string();
    return {};
}

std::string urlDecode(const std::string& s)
{
    std::string o;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) && std::isxdigit(static_cast<unsigned char>(s[i + 2]))) { o += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16)); i += 2; }
        else if (s[i] == '+') o += ' ';
        else o += s[i];
    }
    return o;
}

std::string queryParam(const std::string& target, const std::string& name)
{
    const auto q = target.find('?');
    if (q == std::string::npos) return {};
    const std::string key = name + "=";
    for (std::size_t pos = q + 1; pos < target.size();) {
        const auto amp = target.find('&', pos);
        const std::string part = target.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
        if (part.rfind(key, 0) == 0) return urlDecode(part.substr(key.size()));
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return {};
}

// A path inside the sandbox: relative, no "..", and after resolving symbolic links still under the sandbox root.
bool insideSandbox(const fs::path& root, const std::string& rel, fs::path& out)
{
    if (rel.empty() || rel.find("..") != std::string::npos || rel.find('\0') != std::string::npos) return false;
    const fs::path relative{rel};
    if (relative.has_root_name() || relative.has_root_directory()) return false;   // "/etc", "C:x", "\\server\share"
    std::error_code ec;
    const fs::path base = fs::weakly_canonical(root, ec);
    if (ec) return false;
    const fs::path full = fs::weakly_canonical(base / relative, ec);
    if (ec) return false;
    const std::string b = base.generic_string() + "/", f = full.generic_string() + "/";
    if (f.compare(0, b.size(), b) != 0) return false;
    out = full;
    return true;
}

const char* mimeOf(const std::string& path)
{
    const auto dot = path.rfind('.');
    const std::string ext = dot == std::string::npos ? "" : path.substr(dot);
    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".js" || ext == ".mjs") return "text/javascript; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".json") return "application/json";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".wasm") return "application/wasm";
    return "text/plain; charset=utf-8";
}

}  // namespace sub0squad::portal
