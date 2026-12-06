// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file csv_report.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef CSV_REPORT_HPP
#define CSV_REPORT_HPP

#include "output/text_sink.hpp"
#include "model/type_model.hpp"

#include <vector>

namespace stereocode {

// The CSV reports of the types and of the free functions, each with its header
// A type without methods has a row of its own, and the rows follow the order of the input archive
// The verbose report keeps the 22 columns of Stereocode 1.0 in their order and adds the further facts of each type and function after them
//
void writeTypeCsv           (const std::vector<const typeModel*>&, bool, const textSink&);
void writeFreeFunctionCsv   (const std::vector<const functionModel*>&, const std::vector<typeModel>&, bool, const textSink&);

}  // namespace stereocode

#endif
