// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file json_report.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef JSON_REPORT_HPP
#define JSON_REPORT_HPP

#include "model/type_model.hpp"

#include <string>
#include <vector>

namespace stereocode {

// The version of the form of the JSON report, which grows with each change that a reader of the report must know
constexpr int jsonReportSchemaVersion = 1;

std::string jsonReport (const std::vector<const typeModel*>&, const std::vector<const functionModel*>&, const std::vector<typeModel>&);

}  // namespace stereocode

#endif
