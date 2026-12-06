// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file input_archive.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef INPUT_ARCHIVE_HPP
#define INPUT_ARCHIVE_HPP

#include "archive/srcml_handles.hpp"

#include <memory>
#include <string>
#include <string_view>

namespace stereocode {

// The srcML input of an analysis, a file or a document in memory, which is opened once for the models and once more for each output archive
//
class srcmlInput {
public:
    static srcmlInput                   ofFile          (const std::string&);
    static srcmlInput                   ofDocument      (const std::string&, std::string);
    static srcmlInput                   ofBorrowedDocument (const std::string&, std::string_view);

    const std::string&                  name            () const    { return inputName; }
    bool                                isFile          () const    { return !inMemory; }       // Each read opens the file again
    archivePtr                          open            () const;
    void                                checkWellFormed () const;
private:
    std::string                         inputName;              // File name, or the name of a document for the messages, as standard input
    bool                                inMemory{false};        // The input is a document in memory
    std::string_view                    document;               // Document in memory
    std::shared_ptr<const std::string>  kept;                   // Storage of a document that the input keeps

                                        srcmlInput      () = default;
};

}  // namespace stereocode

#endif
