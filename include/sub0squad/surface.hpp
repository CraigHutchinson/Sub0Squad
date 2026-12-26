#pragma once
/// @file surface.hpp
/// Where a person meets what a kit delivers: a page in a browser or a window on the desktop. Everything that is the same for both (journeys, the drive's
/// report, the gates and the validator that act on it) asks this for what differs: the file that opens it and the words for it.

#include "sub0squad/kit.hpp"
#include "sub0squad/prompts.hpp"

#include <string>
#include <string_view>

namespace sub0squad {

struct Surface
{
    enum class Kind { page, window };
    Kind kind = Kind::page;
    std::string_view entryFile;   ///< the file a person opens, or the program starts at; the module that wires the others writes it
    std::string_view noun;        ///< `page`, `window`
    std::string_view drive;       ///< what drives it, at the start of a heading: `Browser`, `Window`
    std::string_view driver;      ///< the program it is driven in, as a gate's message names it: `Chrome`, `window`
    std::string_view opened;      ///< when an error of its start was seen: `runtime browser error(s) on live index.html load`

    /// `drive` inside a sentence: `browser`, `window`.
    [[nodiscard]] std::string driveWord() const;
};

/// The surface of the projects of `kit`: a page when it starts every workspace with one, a window when they run on the desktop; nullptr when they have none
/// (a library, a command-line program).
[[nodiscard]] const Surface* surfaceOf(const KitManifest& kit);

/// What the prompts that speak of driving the product are rendered with for `kit` (`window`: set for a window, so that a page is what they say otherwise).
[[nodiscard]] PromptValues surfaceValues(const KitManifest& kit);

}  // namespace sub0squad
