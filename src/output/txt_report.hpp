// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file txt_report.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef TXT_REPORT_HPP
#define TXT_REPORT_HPP

#include "output/text_sink.hpp"
#include "model/type_model.hpp"

#include <vector>

namespace stereocode {

// The text reports of the types and of the free functions in the layout of the ICSME 2024 paper
// Each type has a block with its name and stereotypes and then its methods, and the blocks follow the order of the input archive
//
void writeTypeTxt           (const std::vector<const typeModel*>&, const textSink&);
void writeFreeFunctionTxt   (const std::vector<const functionModel*>&, const textSink&);

}  // namespace stereocode

#endif
