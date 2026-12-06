// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file input_archive.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#include "archive/input_archive.hpp"
#include "archive/srcml_namespaces.hpp"
#include "archive/standard_streams.hpp"

#include <libxml/parser.h>
#include <libxml/xmlreader.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <vector>

namespace stereocode {

namespace {
    const std::string_view lfsPointerStart = "version https://git-lfs";

    using filePtr   = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;
    using readerPtr = std::unique_ptr<xmlTextReader, void (*)(xmlTextReaderPtr)>;

    constexpr int quietParse = XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING;

    // Opens a file for reading, or throws with the reason
    //
    filePtr openFile(const std::string& fileName) {
        filePtr file(std::fopen(fileName.c_str(), "rb"), &std::fclose);
        if (!file) throw std::runtime_error("cannot open " + fileName + ": " + std::strerror(errno));
        return file;
    }

    // Throws when the first bytes of an input do not start a srcML document
    //
    void checkStart(std::string_view start, const std::string& name) {
        if (start.empty()) throw std::runtime_error(name + " is empty, not a srcML archive");

        if (start.substr(0, lfsPointerStart.size()) == lfsPointerStart)
            throw std::runtime_error(name + " is a Git LFS pointer, not a srcML archive (run git lfs pull to fetch the archive)");
    }

    // Throws when the file cannot be read or does not start like a srcML document
    //
    void checkFileStart(const std::string& fileName) {
        std::error_code error;
        if (std::filesystem::is_directory(fileName, error))
            throw std::runtime_error(fileName + " is a directory, not a srcML archive");

        const filePtr file = openFile(fileName);
        char start[32] = {};
        const std::size_t length = std::fread(start, 1, sizeof(start), file.get());
        checkStart(std::string_view(start, length), fileName);
    }

    // Throws when the root element is not a srcML unit, since libsrcml waits forever on such a document
    //
    void checkRootElement(readerPtr reader, const std::string& name) {
        if (!reader) throw std::runtime_error("cannot open " + name);

        int status = xmlTextReaderRead(reader.get());
        while (status == 1 && xmlTextReaderNodeType(reader.get()) != XML_READER_TYPE_ELEMENT)
            status = xmlTextReaderRead(reader.get());

        const bool isUnit = status == 1 &&
                            xmlStrEqual(xmlTextReaderConstLocalName(reader.get()), BAD_CAST "unit") &&
                            xmlStrEqual(xmlTextReaderConstNamespaceUri(reader.get()), BAD_CAST srcNamespace);
        if (!isUnit) throw std::runtime_error(name + " is not a srcML archive (its root element is not a srcML unit)");
    }

    constexpr std::size_t chunkSize = 1 << 16;

    // A file that is read in chunks
    //
    struct chunkedFile {
        const std::string&  fileName;
        filePtr             file   = openFile(fileName);
        std::vector<char>   buffer = std::vector<char>(chunkSize);

        std::string_view next() {
            const std::size_t length = std::fread(buffer.data(), 1, buffer.size(), file.get());
            if (std::ferror(file.get())) throw std::runtime_error("cannot read " + fileName);
            return std::string_view(buffer.data(), length);
        }
    };

    // A document in memory that is read in chunks
    //
    struct chunkedDocument {
        std::string_view    rest;

        std::string_view next() {
            const std::string_view bytes = rest.substr(0, chunkSize);
            rest.remove_prefix(bytes.size());
            return bytes;
        }
    };

    // Throws when the chunks of an input are not well-formed XML
    // A SAX parser without callbacks builds nothing and only checks the document
    //
    template <typename chunks>
    void checkWellFormedChunks(chunks input, const std::string& name) {
        xmlSAXHandler noCallbacks{};
        noCallbacks.initialized = XML_SAX2_MAGIC;
        std::unique_ptr<xmlParserCtxt, void (*)(xmlParserCtxtPtr)> parser(
            xmlCreatePushParserCtxt(&noCallbacks, nullptr, nullptr, 0, name.c_str()), &xmlFreeParserCtxt);
        if (!parser) throw std::runtime_error("cannot create an XML parser for " + name);
        xmlCtxtUseOptions(parser.get(), XML_PARSE_HUGE | quietParse);

        bool parsed = true;
        for (std::string_view bytes = input.next(); parsed && !bytes.empty(); bytes = input.next())
            parsed = xmlParseChunk(parser.get(), bytes.data(), static_cast<int>(bytes.size()), 0) == 0;
        if (parsed) xmlParseChunk(parser.get(), nullptr, 0, 1);

        if (!parser->wellFormed) {
            const xmlError* error = xmlCtxtGetLastError(parser.get());
            std::string reason = error && error->message ? error->message : "unknown error";
            while (!reason.empty() && (reason.back() == '\n' || reason.back() == ' ')) reason.pop_back();
            const int line = error ? error->line : 0;
            throw std::runtime_error(name + " is not well-formed XML at line " + std::to_string(line) + ": " + reason);
        }
    }
}

// Names a file as the input, and keeps the bytes of a file that gives them only once, such as a named pipe
//
srcmlInput srcmlInput::ofFile(const std::string& fileName) {
    std::error_code ignored;
    const std::filesystem::file_status status = std::filesystem::status(fileName, ignored);
    if (std::filesystem::exists(status) && !std::filesystem::is_regular_file(status) && !std::filesystem::is_directory(status))
        return ofDocument(fileName, readToEnd(openFile(fileName).get(), fileName));

    srcmlInput input;
    input.inputName = fileName;
    return input;
}

// Takes a document in memory as the input, with a name for the messages
//
srcmlInput srcmlInput::ofDocument(const std::string& name, std::string text) {
    srcmlInput input;
    input.inputName = name;
    input.inMemory  = true;
    input.kept      = std::make_shared<const std::string>(std::move(text));
    input.document  = *input.kept;
    return input;
}

// Takes a document in memory that the caller keeps unchanged as the input, with a name for the messages
//
srcmlInput srcmlInput::ofBorrowedDocument(const std::string& name, std::string_view text) {
    srcmlInput input;
    input.inputName = name;
    input.inMemory  = true;
    input.document  = text;
    return input;
}

// Opens the input for reading at its first unit, after checking that it holds srcML
//
archivePtr srcmlInput::open() const {
    archivePtr archive = createArchive();
    if (inMemory) {
        checkStart(document, inputName);
        // The check ends at the root element, so a document beyond the largest size of the reader loses nothing
        const int size = static_cast<int>(std::min<std::size_t>(document.size(), std::numeric_limits<int>::max()));
        checkRootElement(readerPtr(xmlReaderForMemory(document.data(), size, inputName.c_str(), nullptr, quietParse), &xmlFreeTextReader), inputName);
        if (srcml_archive_read_open_memory(archive.get(), document.data(), document.size()) != SRCML_STATUS_OK)
            throw std::runtime_error("cannot read the srcML archive of " + inputName);
        return archive;
    }

    checkFileStart(inputName);
    checkRootElement(readerPtr(xmlReaderForFile(inputName.c_str(), nullptr, quietParse), &xmlFreeTextReader), inputName);
    if (srcml_archive_read_open_filename(archive.get(), inputName.c_str()) != SRCML_STATUS_OK)
        throw std::runtime_error("cannot read the srcML archive " + inputName);
    return archive;
}

// Throws when the input is not well-formed XML, such as an archive cut off inside or after a unit
// libsrcml reports such damage only on standard error and then reads the archive as if it ended, so the whole input is parsed here
//
void srcmlInput::checkWellFormed() const {
    if (inMemory) checkWellFormedChunks(chunkedDocument{document}, inputName);
    else          checkWellFormedChunks(chunkedFile{inputName}, inputName);
}

}  // namespace stereocode
