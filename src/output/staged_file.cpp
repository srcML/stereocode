// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file staged_file.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#include "output/staged_file.hpp"

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <random>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace stereocode {

namespace {
    // Gives a name beside a file that no file bears, so that a writer harms neither another file nor a second writer of the same file
    //
    std::string unusedNameBeside(const std::string& fileName) {
        std::random_device random;
        for (int attempt = 0; attempt < 100; ++attempt) {
            std::ostringstream name;
            name << fileName << '.' << std::hex << random() << ".tmp";
            std::error_code ignored;
            if (!std::filesystem::exists(name.str(), ignored)) return name.str();
        }
        throw std::runtime_error("cannot name a temporary file beside " + fileName);
    }
}

// Creates the temporary file, so that an output that cannot be written stops the run before any work
//
stagedFile::stagedFile(const std::string& fileName_) : fileName{fileName_}, temporaryFileName{unusedNameBeside(fileName_)} {
    file = std::fopen(temporaryFileName.c_str(), "wb");
    if (!file) throw std::runtime_error("cannot create " + fileName + ": " + std::strerror(errno));
}

// Removes the temporary file of an output that was never published
//
stagedFile::~stagedFile() {
    if (file) std::fclose(file);
    if (!published) std::remove(temporaryFileName.c_str());
}

// Appends text to the temporary file
//
void stagedFile::write(std::string_view text) {
    if (std::fwrite(text.data(), 1, text.size(), file) != text.size())
        throw std::runtime_error("cannot write " + fileName + ": " + std::strerror(errno));
}

// Closes the temporary file, so that a failed write stops the run before any output replaces its file
//
void stagedFile::close() {
    const bool written = std::fflush(file) == 0 && !std::ferror(file);
    const bool closed = std::fclose(file) == 0;
    file = nullptr;
    if (!written || !closed) throw std::runtime_error("cannot write " + fileName);
}

// Moves the closed temporary file to the output file
//
void stagedFile::publish() {
    std::error_code error;
    std::filesystem::rename(temporaryFileName, fileName, error);
    if (error) throw std::runtime_error("cannot replace " + fileName + ": " + error.message());
    published = true;
}

}  // namespace stereocode
