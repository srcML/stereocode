// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file c_interface.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 *
 * The functions of stereocode.h, which turn each exception of the library into a status and the error of the thread
 */

#include "stereocode.h"
#include "archive/input_archive.hpp"
#include "archive/output_archive.hpp"
#include "archive/srcml_handles.hpp"
#include "archive/standard_streams.hpp"
#include "options.hpp"
#include "output/element_facts.hpp"
#include "output/staged_file.hpp"
#include "stereotypes_analyzer.hpp"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

using namespace stereocode;

struct stereocode_options {
    options                     settings;
    stereocode_warning_handler  handler{nullptr};
    void*                       context{nullptr};
};

struct stereocode_function {
    functionFacts   facts;
    std::string     typeName;       // Type of a method, or the type whose body holds a free function
    std::string     xpath;          // XPath of the element, empty without one
};

struct stereocode_type {
    typeFacts                           facts;
    std::vector<std::string>            xpaths;     // XPath of each element of the type
    std::vector<stereocode_function>    methods;
};

struct stereocode_analysis {
    explicit stereocode_analysis(const options& settings) : analyzer{settings} {}

    stereotypesAnalyzer                         analyzer;
    mutable std::atomic<bool>                   inputReplaced{false};   // An output archive replaced the input file, which no archive can read again
    mutable std::once_flag                      recordsBuilt;   // The records are built at their first use, since an output needs none
    mutable std::vector<stereocode_type>        types;
    mutable std::vector<stereocode_function>    freeFunctions;
};

namespace {
    thread_local std::string lastError;
    thread_local bool        errorLost = false;     // The memory was too short for the text of the last error

    void setError(const char* reason) noexcept {
        try {
            lastError = reason;
            errorLost = false;
        }
        catch (...) {
            lastError.clear();
            errorLost = true;
        }
    }

    void keepError() noexcept {
        try {
            throw;
        }
        catch (const std::exception& error) {
            setError(error.what());
        }
        catch (...) {
            setError("unknown error");
        }
    }

    // Runs an action and gives its status, with the message of an exception as the error of the thread
    //
    template <typename action>
    int statusOf(action&& run) {
        try {
            run();
            return STEREOCODE_STATUS_OK;
        }
        catch (...) {
            keepError();
            return STEREOCODE_STATUS_ERROR;
        }
    }

    int invalidArgument(const char* reason) noexcept {
        setError(reason);
        return STEREOCODE_STATUS_INVALID_ARGUMENT;
    }

    options defaultOptions() {
        options settings;
        settings.threads = defaultThreads(std::thread::hardware_concurrency());
        return settings;
    }

    // Computes the analysis of the input that a function gives, or returns null with the error of the thread
    //
    template <typename inputSource>
    stereocode_analysis* analysisOf(const stereocode_options* given, inputSource&& input) {
        try {
            options settings = given ? given->settings : defaultOptions();
            if (given && given->handler) {
                settings.warningHandler = [handler = given->handler, context = given->context](const std::string& message) {
                    handler(message.c_str(), context);
                };
            }
            auto analysis = std::make_unique<stereocode_analysis>(settings);
            analysis->analyzer.analyze(input());
            return analysis.release();
        }
        catch (...) {
            keepError();
            return nullptr;
        }
    }

    // Throws once an output archive replaced the input file, whose elements the analysis then no longer finds
    //
    void checkInputKept(const stereocode_analysis& analysis) {
        if (analysis.inputReplaced)
            throw std::runtime_error("the input file " + analysis.analyzer.input().name() + " was replaced by an output archive of this analysis");
    }

    // Frees memory of libsrcml when its block ends, after the archive that fills the memory has closed
    //
    struct srcmlMemory {
        char*& buffer;

        ~srcmlMemory() { if (buffer) srcml_memory_free(buffer); }
    };

    // Copies the remaining units of an open archive into a document, since an analysis reads its input once more for each output archive
    //
    std::string documentOf(srcml_archive* input) {
        char*       buffer = nullptr;
        std::size_t size   = 0;
        const srcmlMemory memory{buffer};
        {
            archivePtr copy(srcml_archive_clone(input));
            if (!copy || srcml_archive_write_open_memory(copy.get(), &buffer, &size) != SRCML_STATUS_OK)
                throw std::runtime_error("cannot copy the srcML archive");
            int units = 0;
            for (unitPtr unit(srcml_archive_read_unit(input)); unit; unit.reset(srcml_archive_read_unit(input)), ++units)
                checkStatus(srcml_archive_write_unit(copy.get(), unit.get()), "cannot copy a unit of the srcML archive");
            // libsrcml reports neither an archive that is closed nor one that ended, so an archive without a unit counts as a mistake of the caller
            if (units == 0)
                throw std::runtime_error("the srcML archive gives no unit, since it holds none, is not open for reading, or was read to its end");
        }
        if (!buffer) throw std::runtime_error("cannot copy the srcML archive");
        return std::string(buffer, size);
    }

    // Gets a copy of a text in memory that stereocode_memory_free() frees, with a null character after the text
    //
    char* copyOf(const char* text, std::size_t size) {
        char* copy = static_cast<char*>(std::malloc(size + 1));
        if (!copy) throw std::bad_alloc();
        if (size > 0) std::memcpy(copy, text, size);
        copy[size] = '\0';
        return copy;
    }

    std::optional<reportKind> kindOf(stereocode_report report) {
        switch (report) {
            case STEREOCODE_REPORT_JSON:                        return reportKind::json;
            case STEREOCODE_REPORT_CSV_TYPES:                   return reportKind::typeCsv;
            case STEREOCODE_REPORT_CSV_FREE_FUNCTIONS:          return reportKind::freeFunctionCsv;
            case STEREOCODE_REPORT_CSV_TYPES_DETAILED:          return reportKind::detailedTypeCsv;
            case STEREOCODE_REPORT_CSV_FREE_FUNCTIONS_DETAILED: return reportKind::detailedFreeFunctionCsv;
            case STEREOCODE_REPORT_TEXT_TYPES:                  return reportKind::typeTxt;
            case STEREOCODE_REPORT_TEXT_FREE_FUNCTIONS:         return reportKind::freeFunctionTxt;
            case STEREOCODE_REPORT_SETTINGS:                    return reportKind::settings;
        }
        return std::nullopt;
    }

    std::string* userListFile(options& settings, stereocode_user_list list) {
        switch (list) {
            case STEREOCODE_USER_LIST_PRIMITIVES:    return &settings.primitivesFile;
            case STEREOCODE_USER_LIST_IGNORED_CALLS: return &settings.callsFile;
            case STEREOCODE_USER_LIST_SPECIFIERS:    return &settings.specifiersFile;
            case STEREOCODE_USER_LIST_QUERY_METHODS: return &settings.queryMethodsFile;
        }
        return nullptr;
    }

    bool options::* flagOf(unsigned option) {
        switch (option) {
            case STEREOCODE_OPTION_FREE_FUNCTIONS: return &options::freeFunctions;
            case STEREOCODE_OPTION_STRUCTS:        return &options::structs;
            case STEREOCODE_OPTION_INTERFACES:     return &options::interfaces;
            case STEREOCODE_OPTION_UNIONS:         return &options::unions;
            case STEREOCODE_OPTION_ENUMS:          return &options::enums;
            case STEREOCODE_OPTION_COMMENTS:       return &options::comments;
        }
        return nullptr;
    }

    constexpr unsigned everyOption = STEREOCODE_OPTION_FREE_FUNCTIONS | STEREOCODE_OPTION_STRUCTS | STEREOCODE_OPTION_INTERFACES |
                                     STEREOCODE_OPTION_UNIONS | STEREOCODE_OPTION_ENUMS | STEREOCODE_OPTION_COMMENTS;

    int setOptions(stereocode_options* given, unsigned selected, bool enabled) {
        if (!given) return invalidArgument("the options are null");
        if ((selected & ~everyOption) != 0) return invalidArgument("the option is not a value of stereocode_option");

        for (unsigned option = 1; option <= everyOption; option <<= 1)
            if ((selected & option) != 0) given->settings.*flagOf(option) = enabled;
        return STEREOCODE_STATUS_OK;
    }

    stereocode_function recordOf(functionFacts facts, const std::string& typeName) {
        stereocode_function record;
        record.facts    = std::move(facts);
        record.typeName = typeName;
        if (record.facts.element) record.xpath = xpathOf(record.facts.element->path);
        return record;
    }

    // Builds the records of an analysis at their first use, and tells whether the analysis has its records
    //
    bool hasRecords(const stereocode_analysis* analysis) {
        if (!analysis) return false;

        return statusOf([analysis] {
            std::call_once(analysis->recordsBuilt, [analysis] {
                std::vector<stereocode_type> types;
                for (const typeModel* type : analysis->analyzer.reportedTypes()) {
                    stereocode_type record;
                    record.facts = factsOf(*type);
                    for (const elementLocation& element : record.facts.elements) record.xpaths.push_back(xpathOf(element.path));
                    for (const functionModel& method : type->getMethods())
                        record.methods.push_back(recordOf(factsOf(method, type), record.facts.name));
                    types.push_back(std::move(record));
                }

                std::vector<stereocode_function> freeFunctions;
                for (const functionModel* function : analysis->analyzer.reportedFunctions()) {
                    const typeModel* holder = enclosingType(*function, analysis->analyzer.everyType());
                    freeFunctions.push_back(recordOf(factsOf(*function, holder), holder ? reportNameOf(*holder) : ""));
                }

                analysis->types         = std::move(types);
                analysis->freeFunctions = std::move(freeFunctions);
            });
        }) == STEREOCODE_STATUS_OK;
    }

    const char* textOrNull(const std::string& text) {
        return text.empty() ? nullptr : text.c_str();
    }

    const std::vector<std::string>* listOf(const stereocode_type* type, stereocode_type_list list) {
        if (!type) return nullptr;

        switch (list) {
            case STEREOCODE_TYPE_STEREOTYPES:                 return &type->facts.stereotypes;
            case STEREOCODE_TYPE_PARENTS:                     return &type->facts.parents;
            case STEREOCODE_TYPE_INHERITED_PARENTS:           return &type->facts.inheritedParents;
            case STEREOCODE_TYPE_INHERITED_METHOD_SIGNATURES: return &type->facts.inheritedMethodSignatures;
            case STEREOCODE_TYPE_DATA_MEMBERS:                return &type->facts.dataMembers;
        }
        return nullptr;
    }

    const std::vector<std::string>* listOf(const stereocode_function* function, stereocode_function_list list) {
        if (!function) return nullptr;

        switch (list) {
            case STEREOCODE_FUNCTION_STEREOTYPES:           return &function->facts.stereotypes;
            case STEREOCODE_FUNCTION_SPECIFIERS:            return &function->facts.specifiers;
            case STEREOCODE_FUNCTION_ATTRIBUTES:            return &function->facts.attributes;
            case STEREOCODE_FUNCTION_DATA_MEMBERS_USED:     return &function->facts.dataMembersUsed;
            case STEREOCODE_FUNCTION_DATA_MEMBERS_WRITTEN:  return &function->facts.dataMembersWritten;
            case STEREOCODE_FUNCTION_PARAMETERS_USED:       return &function->facts.parametersUsed;
            case STEREOCODE_FUNCTION_PARAMETERS_WRITTEN:    return &function->facts.parametersWritten;
            case STEREOCODE_FUNCTION_GLOBALS_USED:          return &function->facts.globalsUsed;
            case STEREOCODE_FUNCTION_GLOBALS_WRITTEN:       return &function->facts.globalsWritten;
            case STEREOCODE_FUNCTION_CALLS_TO_OWN_TYPE:     return &function->facts.callsToOwnType;
            case STEREOCODE_FUNCTION_CALLS_ON_DATA_MEMBERS: return &function->facts.callsOnDataMembers;
            case STEREOCODE_FUNCTION_CALLS_TO_OTHER_CODE:   return &function->facts.callsToOtherCode;
            case STEREOCODE_FUNCTION_CREATED_OBJECTS:       return &function->facts.createdObjects;
            case STEREOCODE_FUNCTION_RETURNS:               return &function->facts.returns;
            case STEREOCODE_FUNCTION_COLLABORATOR_TYPES:    return &function->facts.collaboratorTypes;
        }
        return nullptr;
    }

    std::size_t sizeOf(const std::vector<std::string>* list) {
        return list ? list->size() : 0;
    }

    const char* itemOf(const std::vector<std::string>* list, std::size_t position) {
        return list && position < list->size() ? (*list)[position].c_str() : nullptr;
    }
}

const char* stereocode_version_string(void) {
    return STEREOCODE_VERSION;
}

const char* stereocode_error_string(void) {
    return errorLost ? "out of memory" : lastError.c_str();
}

void stereocode_memory_free(char* buffer) {
    std::free(buffer);
}

stereocode_options* stereocode_options_create(void) {
    try {
        auto given = std::make_unique<stereocode_options>();
        given->settings = defaultOptions();
        return given.release();
    }
    catch (...) {
        keepError();
        return nullptr;
    }
}

void stereocode_options_free(stereocode_options* given) {
    delete given;
}

int stereocode_options_enable(stereocode_options* given, unsigned option) {
    return setOptions(given, option, true);
}

int stereocode_options_disable(stereocode_options* given, unsigned option) {
    return setOptions(given, option, false);
}

int stereocode_options_set_large_class_threshold(stereocode_options* given, int method_count) {
    if (!given) return invalidArgument("the options are null");
    if (method_count < 0) return invalidArgument("the large-class threshold is negative");

    if (method_count == 0) given->settings.largeClassThreshold.reset();
    else                   given->settings.largeClassThreshold = method_count;
    return STEREOCODE_STATUS_OK;
}

int stereocode_options_set_threads(stereocode_options* given, unsigned threads) {
    if (!given) return invalidArgument("the options are null");
    if (threads > maxThreads) return invalidArgument("the number of threads is above STEREOCODE_MAX_THREADS");

    given->settings.threads = threads == 0 ? defaultThreads(std::thread::hardware_concurrency()) : threads;
    return STEREOCODE_STATUS_OK;
}

int stereocode_options_set_user_list_file(stereocode_options* given, enum stereocode_user_list list, const char* filename) {
    if (!given) return invalidArgument("the options are null");
    std::string* file = userListFile(given->settings, list);
    if (!file) return invalidArgument("the list is not a value of stereocode_user_list");

    return statusOf([file, filename] { *file = filename ? filename : ""; });
}

int stereocode_options_set_warning_handler(stereocode_options* given, stereocode_warning_handler handler, void* context) {
    if (!given) return invalidArgument("the options are null");

    given->handler = handler;
    given->context = context;
    return STEREOCODE_STATUS_OK;
}

stereocode_analysis* stereocode_analyze_filename(const char* srcml_filename, const stereocode_options* given) {
    if (!srcml_filename) {
        invalidArgument("the file name is null");
        return nullptr;
    }
    return analysisOf(given, [srcml_filename] { return srcmlInput::ofFile(srcml_filename); });
}

stereocode_analysis* stereocode_analyze_memory(const char* buffer, size_t size, const stereocode_options* given) {
    if (!buffer) {
        invalidArgument("the buffer is null");
        return nullptr;
    }
    return analysisOf(given, [buffer, size] { return srcmlInput::ofBorrowedDocument("the srcML document", std::string_view(buffer, size)); });
}

stereocode_analysis* stereocode_analyze_FILE(FILE* srcml_file, const stereocode_options* given) {
    if (!srcml_file) {
        invalidArgument("the stream is null");
        return nullptr;
    }
    return analysisOf(given, [srcml_file] {
        const std::string name = srcml_file == stdin ? "standard input" : "the srcML stream";
        return srcmlInput::ofDocument(name, readToEnd(srcml_file, name));
    });
}

stereocode_analysis* stereocode_analyze_archive(struct srcml_archive* archive, const stereocode_options* given) {
    if (!archive) {
        invalidArgument("the archive is null");
        return nullptr;
    }
    return analysisOf(given, [archive] { return srcmlInput::ofDocument("the srcML archive", documentOf(archive)); });
}

void stereocode_analysis_free(stereocode_analysis* analysis) {
    delete analysis;
}

int stereocode_analysis_write_archive_filename(const stereocode_analysis* analysis, const char* srcml_filename) {
    if (!analysis || !srcml_filename) return invalidArgument("the analysis or the file name is null");

    return statusOf([analysis, srcml_filename] {
        checkInputKept(*analysis);
        stagedFile file(srcml_filename);
        outputArchive output = outputArchive::toStream(file.get());
        analysis->analyzer.writeArchive(output);
        file.close();

        const srcmlInput& input = analysis->analyzer.input();
        std::error_code   differentFiles;
        const bool replacesInput = input.isFile() && std::filesystem::equivalent(input.name(), srcml_filename, differentFiles);
        file.publish();
        if (replacesInput) analysis->inputReplaced = true;
    });
}

int stereocode_analysis_write_archive_memory(const stereocode_analysis* analysis, char** buffer, size_t* size) {
    if (!analysis || !buffer || !size) return invalidArgument("the analysis, the buffer, or the size is null");

    return statusOf([analysis, buffer, size] {
        checkInputKept(*analysis);
        char*       archive     = nullptr;
        std::size_t archiveSize = 0;
        const srcmlMemory memory{archive};
        outputArchive output = outputArchive::toMemory(&archive, &archiveSize);
        analysis->analyzer.writeArchive(output);
        if (!archive) throw std::runtime_error("cannot write the output archive");
        *buffer = copyOf(archive, archiveSize);
        *size   = archiveSize;
    });
}

int stereocode_analysis_write_archive_FILE(const stereocode_analysis* analysis, FILE* srcml_file) {
    if (!analysis || !srcml_file) return invalidArgument("the analysis or the stream is null");

    return statusOf([analysis, srcml_file] {
        checkInputKept(*analysis);
        outputArchive output = outputArchive::toStream(srcml_file);
        analysis->analyzer.writeArchive(output);
    });
}

int stereocode_analysis_write_archive(const stereocode_analysis* analysis, struct srcml_archive* archive) {
    if (!analysis || !archive) return invalidArgument("the analysis or the archive is null");

    return statusOf([analysis, archive] {
        checkInputKept(*analysis);
        const int units = analysis->analyzer.units();
        if (units > 1 && srcml_archive_is_solitary_unit(archive))
            throw std::runtime_error("the archive takes one solitary unit, and the analysis holds " + std::to_string(units) + " units");
        outputArchive output = outputArchive::toArchive(archive);
        analysis->analyzer.writeArchive(output);
    });
}

int stereocode_analysis_write_report_filename(const stereocode_analysis* analysis, enum stereocode_report report, const char* filename) {
    if (!analysis || !filename) return invalidArgument("the analysis or the file name is null");
    const std::optional<reportKind> kind = kindOf(report);
    if (!kind) return invalidArgument("the report is not a value of stereocode_report");

    return statusOf([analysis, kind, filename] {
        stagedFile file(filename);
        analysis->analyzer.writeReport(*kind, [&file](std::string_view text) { file.write(text); });
        file.close();
        file.publish();
    });
}

int stereocode_analysis_write_report_memory(const stereocode_analysis* analysis, enum stereocode_report report, char** buffer, size_t* size) {
    if (!analysis || !buffer || !size) return invalidArgument("the analysis, the buffer, or the size is null");
    const std::optional<reportKind> kind = kindOf(report);
    if (!kind) return invalidArgument("the report is not a value of stereocode_report");

    return statusOf([analysis, kind, buffer, size] {
        std::string text;
        analysis->analyzer.writeReport(*kind, [&text](std::string_view part) { text += part; });
        *buffer = copyOf(text.data(), text.size());
        *size   = text.size();
    });
}

int stereocode_analysis_write_report_FILE(const stereocode_analysis* analysis, enum stereocode_report report, FILE* file) {
    if (!analysis || !file) return invalidArgument("the analysis or the stream is null");
    const std::optional<reportKind> kind = kindOf(report);
    if (!kind) return invalidArgument("the report is not a value of stereocode_report");

    return statusOf([analysis, kind, file] {
        analysis->analyzer.writeReport(*kind, [file](std::string_view text) {
            if (std::fwrite(text.data(), 1, text.size(), file) != text.size()) throw std::runtime_error("cannot write the report");
        });
        if (std::fflush(file) != 0 || std::ferror(file)) throw std::runtime_error("cannot write the report");
    });
}

size_t stereocode_analysis_get_type_size(const stereocode_analysis* analysis) {
    return hasRecords(analysis) ? analysis->types.size() : 0;
}

const stereocode_type* stereocode_analysis_get_type(const stereocode_analysis* analysis, size_t position) {
    return hasRecords(analysis) && position < analysis->types.size() ? &analysis->types[position] : nullptr;
}

size_t stereocode_analysis_get_free_function_size(const stereocode_analysis* analysis) {
    return hasRecords(analysis) ? analysis->freeFunctions.size() : 0;
}

const stereocode_function* stereocode_analysis_get_free_function(const stereocode_analysis* analysis, size_t position) {
    return hasRecords(analysis) && position < analysis->freeFunctions.size() ? &analysis->freeFunctions[position] : nullptr;
}

const char* stereocode_type_get_text(const stereocode_type* type, enum stereocode_type_text fact) {
    if (!type) return nullptr;

    switch (fact) {
        case STEREOCODE_TYPE_NAME:     return textOrNull(type->facts.name);
        case STEREOCODE_TYPE_KIND:     return textOrNull(type->facts.kind);
        case STEREOCODE_TYPE_LANGUAGE: return textOrNull(type->facts.language);
        case STEREOCODE_TYPE_FILENAME: return textOrNull(type->facts.fileName);
    }
    return nullptr;
}

long stereocode_type_get_number(const stereocode_type* type, enum stereocode_type_number fact) {
    if (!type) return -1;

    switch (fact) {
        case STEREOCODE_TYPE_LINE:           return type->facts.line;
        case STEREOCODE_TYPE_METHOD_COUNT:   return type->facts.methodCount;
        case STEREOCODE_TYPE_UNKNOWN_PARENT: return type->facts.unknownParent ? 1 : 0;
    }
    return -1;
}

size_t stereocode_type_get_list_size(const stereocode_type* type, enum stereocode_type_list list) {
    return sizeOf(listOf(type, list));
}

const char* stereocode_type_get_list_item(const stereocode_type* type, enum stereocode_type_list list, size_t position) {
    return itemOf(listOf(type, list), position);
}

size_t stereocode_type_get_element_size(const stereocode_type* type) {
    return type ? type->facts.elements.size() : 0;
}

long stereocode_type_get_element_unit(const stereocode_type* type, size_t position) {
    return type && position < type->facts.elements.size() ? type->facts.elements[position].unitNumber : -1;
}

const char* stereocode_type_get_element_xpath(const stereocode_type* type, size_t position) {
    return type ? itemOf(&type->xpaths, position) : nullptr;
}

size_t stereocode_type_get_method_size(const stereocode_type* type) {
    return type ? type->methods.size() : 0;
}

const stereocode_function* stereocode_type_get_method(const stereocode_type* type, size_t position) {
    return type && position < type->methods.size() ? &type->methods[position] : nullptr;
}

const char* stereocode_function_get_text(const stereocode_function* function, enum stereocode_function_text fact) {
    if (!function) return nullptr;

    switch (fact) {
        case STEREOCODE_FUNCTION_NAME:           return textOrNull(function->facts.name);
        case STEREOCODE_FUNCTION_SIGNATURE:      return textOrNull(function->facts.signature);
        case STEREOCODE_FUNCTION_TYPE_NAME:      return textOrNull(function->typeName);
        case STEREOCODE_FUNCTION_LANGUAGE:       return textOrNull(function->facts.language);
        case STEREOCODE_FUNCTION_FILENAME:       return textOrNull(function->facts.fileName);
        case STEREOCODE_FUNCTION_XPATH:          return textOrNull(function->xpath);
        case STEREOCODE_FUNCTION_PARAMETER_LIST: return textOrNull(function->facts.parameterList);
        case STEREOCODE_FUNCTION_RETURN_TYPE:    return textOrNull(function->facts.returnType);
    }
    return nullptr;
}

long stereocode_function_get_number(const stereocode_function* function, enum stereocode_function_number fact) {
    if (!function) return -1;

    switch (fact) {
        case STEREOCODE_FUNCTION_LINE:              return function->facts.line;
        case STEREOCODE_FUNCTION_END_LINE:          return function->facts.endLine;
        case STEREOCODE_FUNCTION_UNIT:              return function->facts.element ? function->facts.element->unitNumber : -1;
        case STEREOCODE_FUNCTION_PARAMETER_COUNT:   return function->facts.parameterCount;
        case STEREOCODE_FUNCTION_STATEMENT_COUNT:   return function->facts.statementCount;
        case STEREOCODE_FUNCTION_OBJECT_STATE_USED: return function->facts.objectStateUsed ? 1 : 0;
    }
    return -1;
}

size_t stereocode_function_get_list_size(const stereocode_function* function, enum stereocode_function_list list) {
    return sizeOf(listOf(function, list));
}

const char* stereocode_function_get_list_item(const stereocode_function* function, enum stereocode_function_list list, size_t position) {
    return itemOf(listOf(function, list), position);
}
