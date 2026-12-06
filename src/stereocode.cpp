// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file stereocode.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#include "CLI11.hpp"
#include "stereocode.h"
#include "archive/source_language.hpp"
#include "archive/standard_streams.hpp"
#include "output/output_names.hpp"
#include "output/staged_file.hpp"

#include <charconv>
#include <cstdio>
#include <deque>
#include <exception>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>

using namespace stereocode;

namespace {
    // Settings of one run, read from the command line
    //
    struct runSettings {
        std::string inputFile;                        // srcML input archive, or - for standard input
        std::string outputFile;                       // srcML output archive annotated with stereotypes, or - for standard output
        std::string reportBase;                       // Name of an output archive, from which the CSV and text reports take their names
        std::string jsonReportFile;                   // JSON report, or - for standard output, or nothing for no JSON report
        std::string primitivesFile;                   // User primitive types (one per line, in sections by language)
        std::string callsFile;                        // User calls to ignore (one per line, in sections by language)
        std::string specifiersFile;                   // User specifiers to ignore (one per line, in sections by language)
        std::string queryMethodsFile;                 // User query methods, whose calls on data members read them (one per line, in sections by language)
        int         largeClassThreshold{0};           // Method threshold for the large type stereotype (e.g., large-class), computed from the run when 0
        unsigned    threads{0};                       // Worker threads that analyze and annotate the units, every hardware thread up to 8 when 0
        bool        freeFunctions{false};             // Identify stereotypes for free functions
        bool        structs{false};                   // Identify stereotypes for structs
        bool        interfaces{false};                // Identify stereotypes for interfaces
        bool        unions{false};                    // Identify stereotypes for unions
        bool        enums{false};                     // Identify stereotypes for enums
        bool        csvReport{false};                 // Write the CSV report
        bool        txtReport{false};                 // Write the text report
        bool        comments{false};                  // Write a "// @stereotype" comment before each labeled element of the srcML output archive
        bool        verboseReport{false};             // Print the lists and write the verbose CSV report
        bool        disableSrcmlOutput{false};        // Skip the srcML output archive
    };

    struct optionsDeleter {
        void operator()(stereocode_options* options) const { stereocode_options_free(options); }
    };

    struct analysisDeleter {
        void operator()(stereocode_analysis* analysis) const { stereocode_analysis_free(analysis); }
    };

    // A report of the run in its temporary file
    //
    struct stagedReport {
        stagedReport(stereocode_report report_, const std::string& fileName) : report{report_}, file{fileName} {}

        stereocode_report   report;
        stagedFile          file;
    };

    // Throws with the reason of a failed call of the library
    //
    void check(int status) {
        if (status != STEREOCODE_STATUS_OK) throw std::runtime_error(stereocode_error_string());
    }

    // Throws when the library could not fill an output, with the name of the output where its stream refused the bytes
    //
    void checkWritten(int status, std::FILE* stream, const std::string& name) {
        if (status != STEREOCODE_STATUS_OK && std::ferror(stream)) throw std::runtime_error("cannot write " + name);
        check(status);
    }

    // Prints the lists and the threshold of an analysis for -b, where a standard error stream that takes no byte stops no run
    //
    void printSettings(const stereocode_analysis* analysis) {
        char*       text = nullptr;
        std::size_t size = 0;
        check(stereocode_analysis_write_report_memory(analysis, STEREOCODE_REPORT_SETTINGS, &text, &size));
        std::fwrite(text, 1, size, stderr);
        stereocode_memory_free(text);
    }

    void printWarning(const char* message, void*) {
        std::cerr << "Warning: " << message << '\n';
    }

    // Accepts a whole number from 1 to a limit, with a message that tells a word apart from a number out of range
    //
    CLI::Validator countUpTo(long long limit, const std::string& description) {
        return CLI::Validator([limit](std::string& input) {
            long long value = 0;
            const char* end = input.data() + input.size();
            const auto [last, error] = std::from_chars(input.data(), end, value);
            if (error == std::errc::invalid_argument || last != end) return input + " is not a whole number";
            if (error == std::errc::result_out_of_range || value < 1 || value > limit) return input + " is not from 1 to " + std::to_string(limit);
            return std::string();
        }, description);
    }

    // Accepts the name of an existing file or the name of standard input
    //
    CLI::Validator existingFileOrStandardInput() {
        return CLI::Validator([](std::string& input) { return input == standardStream ? std::string() : CLI::ExistingFile(input); }, "FILE");
    }

    // Gets the options of the library for the settings of the run
    //
    std::unique_ptr<stereocode_options, optionsDeleter> optionsOf(const runSettings& settings) {
        std::unique_ptr<stereocode_options, optionsDeleter> options(stereocode_options_create());
        if (!options) throw std::runtime_error(stereocode_error_string());

        unsigned selected = 0;
        if (settings.freeFunctions) selected |= STEREOCODE_OPTION_FREE_FUNCTIONS;
        if (settings.structs)       selected |= STEREOCODE_OPTION_STRUCTS;
        if (settings.interfaces)    selected |= STEREOCODE_OPTION_INTERFACES;
        if (settings.unions)        selected |= STEREOCODE_OPTION_UNIONS;
        if (settings.enums)         selected |= STEREOCODE_OPTION_ENUMS;
        if (settings.comments)      selected |= STEREOCODE_OPTION_COMMENTS;
        check(stereocode_options_enable(options.get(), selected));
        check(stereocode_options_set_large_class_threshold(options.get(), settings.largeClassThreshold));
        check(stereocode_options_set_threads(options.get(), settings.threads));

        auto setUserList = [&options](stereocode_user_list list, const std::string& fileName) {
            if (!fileName.empty()) check(stereocode_options_set_user_list_file(options.get(), list, fileName.c_str()));
        };
        setUserList(STEREOCODE_USER_LIST_PRIMITIVES,    settings.primitivesFile);
        setUserList(STEREOCODE_USER_LIST_IGNORED_CALLS, settings.callsFile);
        setUserList(STEREOCODE_USER_LIST_SPECIFIERS,    settings.specifiersFile);
        setUserList(STEREOCODE_USER_LIST_QUERY_METHODS, settings.queryMethodsFile);
        check(stereocode_options_set_warning_handler(options.get(), printWarning, nullptr));
        return options;
    }
}

int main (int argc, char const *argv[]) try {
    openClosedStandardStreams();
    runSettings settings;

    CLI::App app{"Stereocode classifies methods, free functions, and types (e.g., classes) of C, C++, C#, Java, Python, JavaScript, and TypeScript code by their stereotypes.\n"};
    app.footer("The files of -p, -c, -s, and -q hold one entry per line. A line " + sectionHeadersText() + " limits the entries after it to that language. "
               "A line that starts with # is a comment.");

    // The descriptions follow the options table of README.md
    app.add_option("input-archive",            settings.inputFile,               "srcML archive to analyze, a file name that ends in .xml, or - for standard input (default without a file name)")
        ->check(existingFileOrStandardInput());
    app.add_option("-o,--output-file",         settings.outputFile,              "Output archive, or - for standard output (default <input>.stereotypes.xml, or standard output for standard input)");
    app.add_option("-p,--primitive-file",      settings.primitivesFile,          "File of extra types that count as primitive (e.g., a typedef of int)")->check(CLI::ExistingFile);
    app.add_option("-c,--call-file",           settings.callsFile,               "File of extra calls to ignore (e.g., a logging function)")->check(CLI::ExistingFile);
    app.add_option("-s,--specifier-file",      settings.specifiersFile,          "File of extra specifiers to strip from types (e.g., an export macro)")->check(CLI::ExistingFile);
    app.add_option("-q,--query-file",          settings.queryMethodsFile,        "File of extra methods whose calls leave the object unchanged (e.g., size)")->check(CLI::ExistingFile);
    app.add_option("-l,--large-class",         settings.largeClassThreshold,     "Method count above which a type can be a large-class (default mean plus standard deviation over all types)")
        ->check(countUpTo(std::numeric_limits<int>::max(), "POSITIVE"));
    app.add_option("-j,--threads",             settings.threads,                 "Number of threads (default all available up to 8, at most 256)")
        ->check(countUpTo(STEREOCODE_MAX_THREADS, "1 to 256"));
    app.add_flag  ("-f,--free-function",       settings.freeFunctions,           "Stereotypes free functions and static methods");
    app.add_flag  ("-i,--interface",           settings.interfaces,              "Stereotypes interfaces (C#, Java, and TypeScript)");
    app.add_flag  ("-u,--union",               settings.unions,                  "Stereotypes unions (C and C++)");
    app.add_flag  ("-e,--enum",                settings.enums,                   "Stereotypes enums (Java)");
    app.add_flag  ("-t,--struct",              settings.structs,                 "Stereotypes structs (C, C++, and C#)");
    app.add_flag  ("-r,--csv-report",          settings.csvReport,               "Writes a CSV report of the stereotypes");
    app.add_flag  ("-x,--txt-report",          settings.txtReport,               "Writes a text report of the stereotypes");
    app.add_option("-n,--json-report",         settings.jsonReportFile,          "Writes a JSON report of the stereotypes and the facts of each type and function to a file, or to standard output with -");
    app.add_flag  ("-b,--verbose",             settings.verboseReport,           "Writes a detailed CSV report (e.g., the calls and the data members of each function) and prints the settings in use");
    app.add_flag  ("-d,--no-srcml-output,--srcmlOutput", settings.disableSrcmlOutput, "Writes no output archive, only the reports of -r, -x, -b, or -n");
    app.add_flag  ("-m,--comment",             settings.comments,                "Inserts a // @stereotype <labels> comment (# @stereotype <labels> in Python) before each stereotyped element");
    app.set_version_flag("-v,--version",       std::string("Stereocode v") + stereocode_version_string(), "Prints the version");
    app.set_help_flag("-h,--help",             "Prints the options");

    CLI11_PARSE(app, argc, argv);

    // A terminal sends no archive, so a run without an input archive reads standard input only from a pipe or a file
    if (settings.inputFile.empty()) {
        if (standardInputIsTerminal()) {
            std::cerr << "Error: No input archive. Name a srcML archive or send one to standard input.\n";
            return 1;
        }
        settings.inputFile = standardStream;
    }
    const bool fromStandardInput = settings.inputFile == standardStream;

    // Validate input file extension
    if (!fromStandardInput && (settings.inputFile.size() < 4 || settings.inputFile.substr(settings.inputFile.size() - 4) != ".xml")) {
        std::cerr << "Error: Input archive must have a valid .xml extension.\n";
        return 1;
    }

    // The comments belong to the srcML output archive, which -d disables
    if (settings.comments && settings.disableSrcmlOutput) {
        std::cerr << "Error: The --comment (-m) flag writes the comments into the srcML output archive, which --no-srcml-output (-d) disables.\n";
        return 1;
    }

    // Ensure that if srcML output is disabled, a report is requested
    if (settings.disableSrcmlOutput && !settings.csvReport && !settings.verboseReport && !settings.txtReport && settings.jsonReportFile.empty()) {
        std::cerr << "Error: The --no-srcml-output (-d) flag disables the srcML output archive. "
                  << "You must specify --csv-report (-r), --verbose (-b), --txt-report (-x), or --json-report (-n) to generate output.\n";
        return 1;
    }

    if (settings.outputFile.empty()) settings.outputFile = fromStandardInput ? standardStream : defaultOutputFile(settings.inputFile);

    if (settings.jsonReportFile == standardStream && settings.outputFile == standardStream && !settings.disableSrcmlOutput) {
        std::cerr << "Error: Standard output takes the output archive or the JSON report, not the two. "
                  << "Add --no-srcml-output (-d) or name a file with --output-file (-o).\n";
        return 1;
    }

    // The CSV and text reports take their names from the output archive, also with -d, or from the input archive beside standard output
    settings.reportBase = settings.outputFile;
    if (settings.reportBase == standardStream) settings.reportBase = fromStandardInput ? "" : defaultOutputFile(settings.inputFile);
    if (settings.reportBase.empty() && (settings.csvReport || settings.verboseReport || settings.txtReport)) {
        std::cerr << "Error: The reports take their names from the output archive. "
                  << "Name a file with --output-file (-o) for the reports of standard input.\n";
        return 1;
    }

    const std::unique_ptr<stereocode_options, optionsDeleter> options = optionsOf(settings);

    // Created before the analysis, so that an output that cannot be written stops the run at once
    const bool toStandardOutput     = !settings.disableSrcmlOutput && settings.outputFile == standardStream;
    const bool jsonToStandardOutput = settings.jsonReportFile == standardStream;
    std::optional<stagedFile> archiveFile;
    if (!settings.disableSrcmlOutput && !toStandardOutput) archiveFile.emplace(settings.outputFile);
    std::deque<stagedReport> reports;
    if (settings.csvReport || settings.verboseReport) {
        const reportNames names = reportNamesFor(settings.reportBase, ".csv");
        reports.emplace_back(settings.verboseReport ? STEREOCODE_REPORT_CSV_TYPES_DETAILED : STEREOCODE_REPORT_CSV_TYPES, names.types);
        if (settings.freeFunctions)
            reports.emplace_back(settings.verboseReport ? STEREOCODE_REPORT_CSV_FREE_FUNCTIONS_DETAILED : STEREOCODE_REPORT_CSV_FREE_FUNCTIONS, names.freeFunctions);
    }
    if (settings.txtReport) {
        const reportNames names = reportNamesFor(settings.reportBase, ".txt");
        reports.emplace_back(STEREOCODE_REPORT_TEXT_TYPES, names.types);
        if (settings.freeFunctions) reports.emplace_back(STEREOCODE_REPORT_TEXT_FREE_FUNCTIONS, names.freeFunctions);
    }
    if (!settings.jsonReportFile.empty() && !jsonToStandardOutput) reports.emplace_back(STEREOCODE_REPORT_JSON, settings.jsonReportFile);

    // Compute stereotypes
    const std::unique_ptr<stereocode_analysis, analysisDeleter> analysis(
        fromStandardInput ? stereocode_analyze_FILE(binaryStandardInput(), options.get())
                          : stereocode_analyze_filename(settings.inputFile.c_str(), options.get()));
    if (!analysis) throw std::runtime_error(stereocode_error_string());

    if (settings.verboseReport) printSettings(analysis.get());

    for (stagedReport& report : reports)
        checkWritten(stereocode_analysis_write_report_FILE(analysis.get(), report.report, report.file.get()), report.file.get(), report.file.name());
    if (archiveFile) checkWritten(stereocode_analysis_write_archive_FILE(analysis.get(), archiveFile->get()), archiveFile->get(), archiveFile->name());
    for (stagedReport& report : reports) report.file.close();
    if (archiveFile) archiveFile->close();

    // Each output replaces its file only once every output is complete, and the reports go first, since -o may name the input
    for (stagedReport& report : reports) report.file.publish();
    if (archiveFile) archiveFile->publish();

    // Standard output receives its output last, so that a reader that closes it early leaves no temporary file of a report
    if (toStandardOutput) checkWritten(stereocode_analysis_write_archive_FILE(analysis.get(), binaryStandardOutput()), stdout, "standard output");
    if (jsonToStandardOutput)
        checkWritten(stereocode_analysis_write_report_FILE(analysis.get(), STEREOCODE_REPORT_JSON, binaryStandardOutput()), stdout, "standard output");

    return 0;
}
catch (const std::exception& error) {
    std::cerr << "Error: " << error.what() << '\n';
    return 1;
}
