#pragma once
/// @file reviewer.hpp
/// The reviewer role of the loop (docs/architecture/loop-core.md sections 4.2, 5.4 and 5.5): one model call, in a context of its own, that reads a node's contract, the
/// files of one pass and the harness's evidence and answers with a `review-1`. It is never shown the author's conversation, its replies or its reasoning: independence is a
/// fact of what the job is given, not a promise.

#include <string>
#include <vector>

namespace sub0squad {

/// `llm-reviewer --workflow-dir D --item I --attempt N --engine E [--independence other-engine|fresh-context] [--panel 1|2] [--scope off|echo|reviewed] [--timeout S] [--max-tokens N]`
/// Writes `items/I/attempt-N/review.json` (`review-2.json` for the second panel reviewer) and the review's summary as the job's result. The reply is one line per
/// fact (`VERDICT: ...`, `STATEMENT | ...`, `SCOPE | ...`, `FINDING | ...`); a malformed one is sent back once with the reason. Exit 0 review written, 2 the engine failed,
/// 3 no usable reply after the correction (the engine then falls back to a mechanical critique), 1 the node or its files cannot be read, 64 usage.
[[nodiscard]] int runLlmReviewer(const std::vector<std::string>& args);

}  // namespace sub0squad
