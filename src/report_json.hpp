#pragma once
// Internal: the one JSON form of a Diagnostic, shared by the run report (test_report.cpp) and the verdict (verdict.cpp).
#include "json_util.hpp"
#include "sub0squad/test_report.hpp"

namespace sub0squad::json {

/// Write `d` as one object; empty and zero fields are left out.
void writeDiagnostic(Writer& w, const Diagnostic& d);
/// Read what writeDiagnostic wrote. Throws simdjson::simdjson_error on a wrong shape.
[[nodiscard]] Diagnostic readDiagnostic(simdjson::ondemand::object object);

}  // namespace sub0squad::json
