// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file output_archive.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#include "archive/output_archive.hpp"
#include "output/annotated_unit.hpp"

#include <stdexcept>

namespace stereocode {

// Names a stream as the output, which stays open after the archive
//
outputArchive outputArchive::toStream(std::FILE* stream) {
    outputArchive output;
    output.stream = stream;
    return output;
}

// Names memory of libsrcml as the output, which the caller frees with srcml_memory_free()
//
outputArchive outputArchive::toMemory(char** buffer, std::size_t* size) {
    outputArchive output;
    output.buffer = buffer;
    output.size   = size;
    return output;
}

// Names an archive that the caller opened for writing as the output, which keeps its own root element and stays open
//
outputArchive outputArchive::toArchive(srcml_archive* archive) {
    outputArchive output;
    output.archive = archive;
    return output;
}

// Opens a clone of the input archive, which keeps its namespaces, for writing to the stream or to memory
//
void outputArchive::open(srcml_archive* inputArchive) {
    if (archive) return;

    clone.reset(srcml_archive_clone(inputArchive));
    const bool opened = clone && (stream ? srcml_archive_write_open_FILE(clone.get(), stream)
                                         : srcml_archive_write_open_memory(clone.get(), buffer, size)) == SRCML_STATUS_OK;
    if (!opened) throw std::runtime_error("cannot open the output archive for writing");
    archive = clone.get();
}

// Appends a unit to the archive
//
void outputArchive::write(const annotatedUnit& unit) {
    checkStatus(srcml_archive_write_unit(archive, unit.get()), "cannot write a unit to the output archive");
}

// Completes the archive on its stream or in memory, while an archive of the caller stays open
//
void outputArchive::close() {
    clone.reset();
    archive = nullptr;
    if (stream && (std::fflush(stream) != 0 || std::ferror(stream))) throw std::runtime_error("cannot write the output archive");
}

}  // namespace stereocode
