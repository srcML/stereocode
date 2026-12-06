// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file helper_functions.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef HELPER_FUNCTIONS_HPP
#define HELPER_FUNCTIONS_HPP

#include "model/variable_model.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace stereocode {

namespace HELPERS {
    std::string                     escapeCSV                     (const std::string&);
    int                             extractFirstLineNumber        (const std::string&);
    bool                            isSubstringAtBeginning        (const std::string&, const std::string&);
    void                            removeBracketSuffix           (std::string&);
    void                            removeNamespace               (std::string&, std::string_view, bool);
    void                            removeWhitespace              (std::string&);
    void                            nameFilter                    (std::string&, std::vector<std::string>&, std::string_view, bool);
    std::string                     typeStructure                 (std::string);
    std::string                     signatureSlots                (int);
    std::string                     conversionTypeOf              (const std::string&);
};

}  // namespace stereocode

#endif
