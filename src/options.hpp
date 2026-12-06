// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file options.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef OPTIONS_HPP
#define OPTIONS_HPP

#include <algorithm>
#include <functional>
#include <optional>
#include <string>

namespace stereocode {

// Settings of one analysis, which the library receives through stereocode.h
//
struct options {
    std::string primitivesFile;                   // User primitive types (one per line, in sections by language)
    std::string callsFile;                        // User calls to ignore (one per line, in sections by language)
    std::string specifiersFile;                   // User specifiers to ignore (one per line, in sections by language)
    std::string queryMethodsFile;                 // User query methods, whose calls on data members read them (one per line, in sections by language)
    std::optional<int> largeClassThreshold;       // Method threshold for the large type stereotype (e.g., large-class), computed from the run when not given
    unsigned    threads{1};                       // Worker threads that analyze and annotate the units
    bool        freeFunctions{false};             // Identify stereotypes for free functions
    bool        structs{false};                   // Identify stereotypes for structs
    bool        interfaces{false};                // Identify stereotypes for interfaces
    bool        unions{false};                    // Identify stereotypes for unions
    bool        enums{false};                     // Identify stereotypes for enums
    bool        comments{false};                  // Write a "// @stereotype" comment before each labeled element of the srcML output archive
    std::function<void(const std::string&)> warningHandler; // Receives each warning of the analysis, which is dropped without a handler

    void        warn(const std::string& message) const { if (warningHandler) warningHandler(message); }
};

// Each worker keeps a query engine and units of its own in memory, and the limit keeps a mistyped count from exhausting the memory
constexpr unsigned maxThreads = 256;

// Worker threads of a run without -j: every hardware thread up to 8, since the memory of a run grows with each worker
//
constexpr unsigned defaultThreads(unsigned hardwareThreads) { return std::clamp(hardwareThreads, 1u, 8u); }

}  // namespace stereocode

#endif
