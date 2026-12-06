// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file output_archive.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef OUTPUT_ARCHIVE_HPP
#define OUTPUT_ARCHIVE_HPP

#include "archive/srcml_handles.hpp"

#include <cstddef>
#include <cstdio>

namespace stereocode {

class annotatedUnit;

// The srcML output archive with the stereotype attributes: a clone of the input archive on a stream or in memory, or an archive of the caller
//
class outputArchive {
public:
    static outputArchive        toStream        (std::FILE*);
    static outputArchive        toMemory        (char**, std::size_t*);
    static outputArchive        toArchive       (srcml_archive*);

    void                        open            (srcml_archive*);
    void                        write           (const annotatedUnit&);
    void                        close           ();
private:
    std::FILE*                  stream{nullptr};        // Stream that stays open after the archive
    char**                      buffer{nullptr};        // Receives the memory of libsrcml with the archive at the close
    std::size_t*                size{nullptr};          // Receives the size of that memory
    archivePtr                  clone;                  // Clone of the input archive, opened for writing
    srcml_archive*              archive{nullptr};       // Archive that receives the units, the clone or the archive of the caller

                                outputArchive   () = default;
};

}  // namespace stereocode

#endif
