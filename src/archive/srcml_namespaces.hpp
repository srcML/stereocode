// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file srcml_namespaces.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef SRCML_NAMESPACES_HPP
#define SRCML_NAMESPACES_HPP

namespace stereocode {

// Namespace of the srcML elements
inline constexpr const char* srcNamespace        = "http://www.srcML.org/srcML/src";

// Namespace of the TypeScript elements of a JavaScript unit, such as ts:interface and ts:type
inline constexpr const char* typeScriptNamespace = "http://www.srcML.org/srcML/TypeScript";

// Namespace of the stereotype attribute in the srcML output
inline constexpr const char* stereotypeNamespace = "http://www.srcML.org/srcML/stereotype";
inline constexpr const char* positionNamespace   = "http://www.srcML.org/srcML/position";

}  // namespace stereocode

#endif
