// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file standard_streams.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#include "archive/standard_streams.hpp"

#include <stdexcept>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace stereocode {

namespace {
    // Keeps the bytes of a stream unchanged, since Windows translates the line ends of a text stream
    //
    void setBinaryMode([[maybe_unused]] std::FILE* stream) {
#ifdef _WIN32
        _setmode(_fileno(stream), _O_BINARY);
#endif
    }
}

// Gives each closed standard stream the null device
// Otherwise, the first file that a run opens takes the number of the closed stream, and a message for the stream enters that file
//
void openClosedStandardStreams() {
#ifndef _WIN32
    for (int stream = STDIN_FILENO; stream <= STDERR_FILENO; ++stream)
        if (fcntl(stream, F_GETFD) == -1 && errno == EBADF && open("/dev/null", O_RDWR) != stream) return;
#endif
}

// Tells whether standard input is a terminal, which sends no archive
//
bool standardInputIsTerminal() {
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

// Gets standard input for the bytes of an archive
//
std::FILE* binaryStandardInput() {
    setBinaryMode(stdin);
    return stdin;
}

// Reads a stream to its end, with a name of the stream for the message of a failed read
//
std::string readToEnd(std::FILE* stream, const std::string& name) {
    std::string text;
    char buffer[1 << 16];
    std::size_t length = 0;
    while ((length = std::fread(buffer, 1, sizeof(buffer), stream)) > 0) text.append(buffer, length);
    if (std::ferror(stream)) throw std::runtime_error("cannot read " + name);
    return text;
}

// Gets standard output for the bytes of an archive
//
std::FILE* binaryStandardOutput() {
    setBinaryMode(stdout);
    return stdout;
}

}  // namespace stereocode
