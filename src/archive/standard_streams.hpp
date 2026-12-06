// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file standard_streams.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef STANDARD_STREAMS_HPP
#define STANDARD_STREAMS_HPP

#include <cstdio>
#include <string>

namespace stereocode {

// The name that stands for standard input or standard output in place of a file name
inline const char* const standardStream = "-";

void        openClosedStandardStreams ();
bool        standardInputIsTerminal ();
std::FILE*  binaryStandardInput     ();
std::FILE*  binaryStandardOutput    ();
std::string readToEnd               (std::FILE*, const std::string&);

}  // namespace stereocode

#endif
