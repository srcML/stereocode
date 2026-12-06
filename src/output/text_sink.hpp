// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file text_sink.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef TEXT_SINK_HPP
#define TEXT_SINK_HPP

#include <functional>
#include <string_view>

namespace stereocode {

// Receives a report piece by piece, such as a file or a text in memory
using textSink = std::function<void(std::string_view)>;

}  // namespace stereocode

#endif
