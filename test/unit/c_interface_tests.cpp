// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file c_interface_tests.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#include "doctest.h"
#include "stereocode.h"

#include <srcml.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
    const std::string declaration = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";

    // class A { int x; public: int getX() const { return x; } };
    const std::string classA =
        R"(<class>class <name>A</name> <block>{<private type="default">
    <decl_stmt><decl><type><name>int</name></type> <name>x</name></decl>;</decl_stmt>
</private><public>public:
    <function><type><name>int</name></type> <name>getX</name><parameter_list>()</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>x</name></expr>;</return> </block_content>}</block></function>
</public>}</block>;</class>)";

    // int twice(int v) { return 2 * v; }
    const std::string functionTwice =
        R"(<function><type><name>int</name></type> <name>twice</name><parameter_list>(<parameter><decl><type><name>int</name></type> <name>v</name></decl></parameter>)</parameter_list> <block>{<block_content> <return>return <expr><literal type="number">2</literal> <operator>*</operator> <name>v</name></expr>;</return> </block_content>}</block></function>)";

    // The file sample.cpp with the class and the function, as one unit without an archive around it
    const std::string sampleUnit = declaration +
        R"(<unit xmlns="http://www.srcML.org/srcML/src" revision="1.0.0" language="C++" filename="sample.cpp">)" + classA + "\n\n" + functionTwice + "\n</unit>\n";

    // An archive of two files, the class in a.cpp and the function in twice.cpp
    const std::string sampleArchive = declaration +
        R"(<unit xmlns="http://www.srcML.org/srcML/src" revision="1.0.0">)" "\n\n"
        R"(<unit revision="1.0.0" language="C++" filename="a.cpp">)" + classA + "\n</unit>\n\n"
        R"(<unit revision="1.0.0" language="C++" filename="twice.cpp">)" + functionTwice + "\n</unit>\n\n</unit>\n";

    const std::string labeledClass    = R"(<class st:stereotype="data-provider data-class small-class">)";
    const std::string labeledMethod   = R"(<function st:stereotype="get">)";
    const std::string labeledFunction = R"(<function st:stereotype="property">)";

    struct optionsDeleter {
        void operator()(stereocode_options* options) const { stereocode_options_free(options); }
    };

    struct analysisDeleter {
        void operator()(stereocode_analysis* analysis) const { stereocode_analysis_free(analysis); }
    };

    using optionsPtr  = std::unique_ptr<stereocode_options, optionsDeleter>;
    using analysisPtr = std::unique_ptr<stereocode_analysis, analysisDeleter>;

    optionsPtr optionsWith(unsigned selected) {
        optionsPtr options(stereocode_options_create());
        REQUIRE(options);
        REQUIRE(stereocode_options_enable(options.get(), selected) == STEREOCODE_STATUS_OK);
        return options;
    }

    // Analyzes a document, which the caller keeps until the analysis is freed
    //
    analysisPtr analysisOf(const std::string& document, unsigned selected = STEREOCODE_OPTION_FREE_FUNCTIONS) {
        return analysisPtr(stereocode_analyze_memory(document.data(), document.size(), optionsWith(selected).get()));
    }

    // Gets a text of the library, where a missing text is marked
    //
    std::string textOf(const char* text) {
        return text ? text : "<null>";
    }

    template <typename record, typename listName, typename sizeFunction, typename itemFunction>
    std::vector<std::string> listOf(const record* element, listName list, sizeFunction size, itemFunction item) {
        std::vector<std::string> items;
        for (std::size_t position = 0; position < size(element, list); ++position) items.push_back(textOf(item(element, list, position)));
        return items;
    }

    std::vector<std::string> listOf(const stereocode_type* type, stereocode_type_list list) {
        return listOf(type, list, stereocode_type_get_list_size, stereocode_type_get_list_item);
    }

    std::vector<std::string> listOf(const stereocode_function* function, stereocode_function_list list) {
        return listOf(function, list, stereocode_function_get_list_size, stereocode_function_get_list_item);
    }

    std::string reportOf(const stereocode_analysis* analysis, stereocode_report report) {
        char*       buffer = nullptr;
        std::size_t size   = 0;
        REQUIRE(stereocode_analysis_write_report_memory(analysis, report, &buffer, &size) == STEREOCODE_STATUS_OK);
        REQUIRE(buffer[size] == '\0');
        std::string text(buffer, size);
        stereocode_memory_free(buffer);
        return text;
    }

    std::string archiveOf(const stereocode_analysis* analysis) {
        char*       buffer = nullptr;
        std::size_t size   = 0;
        REQUIRE(stereocode_analysis_write_archive_memory(analysis, &buffer, &size) == STEREOCODE_STATUS_OK);
        REQUIRE(buffer[size] == '\0');
        std::string text(buffer, size);
        stereocode_memory_free(buffer);
        return text;
    }

    std::string contentOf(std::FILE* file) {
        std::rewind(file);
        std::string text;
        char buffer[4096];
        std::size_t length = 0;
        while ((length = std::fread(buffer, 1, sizeof(buffer), file)) > 0) text.append(buffer, length);
        return text;
    }

    std::string contentOf(const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    using names = std::vector<std::string>;

    // A file name in a folder of its own, which is removed with every file in it at the end of a test
    //
    struct temporaryFile {
        explicit temporaryFile(const std::string& name) : folder{std::filesystem::temp_directory_path() / (name + ".folder")}, path{folder / name} {
            std::filesystem::remove_all(folder);
            std::filesystem::create_directory(folder);
        }
        ~temporaryFile() {
            std::error_code ignored;
            std::filesystem::remove_all(folder, ignored);
        }

        // Names of the other files of the folder, such as a temporary file that a writer left
        names otherFiles() const {
            names others;
            for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder))
                if (entry.path() != path) others.push_back(entry.path().filename().string());
            std::sort(others.begin(), others.end());
            return others;
        }

        std::filesystem::path folder;
        std::filesystem::path path;
    };

    int occurrences(const std::string& text, const std::string& part) {
        int count = 0;
        for (std::size_t position = text.find(part); position != std::string::npos; position = text.find(part, position + 1)) ++count;
        return count;
    }

    void collectWarning(const char* message, void* context) {
        static_cast<std::vector<std::string>*>(context)->push_back(message);
    }
}

TEST_CASE("An analysis gives the record of each labeled type with its methods") {
    const analysisPtr analysis = analysisOf(sampleUnit);
    REQUIRE(analysis);

    REQUIRE(stereocode_analysis_get_type_size(analysis.get()) == 1);
    const stereocode_type* type = stereocode_analysis_get_type(analysis.get(), 0);
    REQUIRE(type);
    CHECK(textOf(stereocode_type_get_text(type, STEREOCODE_TYPE_NAME)) == "A");
    CHECK(textOf(stereocode_type_get_text(type, STEREOCODE_TYPE_KIND)) == "class");
    CHECK(textOf(stereocode_type_get_text(type, STEREOCODE_TYPE_LANGUAGE)) == "C++");
    CHECK(textOf(stereocode_type_get_text(type, STEREOCODE_TYPE_FILENAME)) == "sample.cpp");
    CHECK(stereocode_type_get_number(type, STEREOCODE_TYPE_METHOD_COUNT) == 1);
    CHECK(stereocode_type_get_number(type, STEREOCODE_TYPE_UNKNOWN_PARENT) == 0);
    CHECK(listOf(type, STEREOCODE_TYPE_STEREOTYPES) == names{"data-provider", "data-class", "small-class"});
    CHECK(listOf(type, STEREOCODE_TYPE_DATA_MEMBERS) == names{"x"});
    CHECK(listOf(type, STEREOCODE_TYPE_PARENTS).empty());

    REQUIRE(stereocode_type_get_element_size(type) == 1);
    CHECK(stereocode_type_get_element_unit(type, 0) == 1);
    CHECK(textOf(stereocode_type_get_element_xpath(type, 0)) == "/*/*[1]");

    REQUIRE(stereocode_type_get_method_size(type) == 1);
    const stereocode_function* method = stereocode_type_get_method(type, 0);
    REQUIRE(method);
    CHECK(textOf(stereocode_function_get_text(method, STEREOCODE_FUNCTION_NAME)) == "getX");
    CHECK(textOf(stereocode_function_get_text(method, STEREOCODE_FUNCTION_SIGNATURE)) == "getX()");
    CHECK(textOf(stereocode_function_get_text(method, STEREOCODE_FUNCTION_TYPE_NAME)) == "A");
    CHECK(textOf(stereocode_function_get_text(method, STEREOCODE_FUNCTION_RETURN_TYPE)) == "int");
    CHECK(textOf(stereocode_function_get_text(method, STEREOCODE_FUNCTION_PARAMETER_LIST)) == "()");
    CHECK(textOf(stereocode_function_get_text(method, STEREOCODE_FUNCTION_XPATH)) == "/*/*[1]/*[2]/*[2]/*[1]");
    CHECK(stereocode_function_get_number(method, STEREOCODE_FUNCTION_UNIT) == 1);
    CHECK(stereocode_function_get_number(method, STEREOCODE_FUNCTION_PARAMETER_COUNT) == 0);
    CHECK(stereocode_function_get_number(method, STEREOCODE_FUNCTION_STATEMENT_COUNT) == 1);
    CHECK(stereocode_function_get_number(method, STEREOCODE_FUNCTION_OBJECT_STATE_USED) == 1);
    CHECK(listOf(method, STEREOCODE_FUNCTION_STEREOTYPES) == names{"get"});
    CHECK(listOf(method, STEREOCODE_FUNCTION_SPECIFIERS) == names{"const"});
    CHECK(listOf(method, STEREOCODE_FUNCTION_DATA_MEMBERS_USED) == names{"x"});
    CHECK(listOf(method, STEREOCODE_FUNCTION_DATA_MEMBERS_WRITTEN).empty());
    CHECK(listOf(method, STEREOCODE_FUNCTION_RETURNS) == names{"data-member"});
}

TEST_CASE("An analysis gives the record of each free function only with the option for free functions") {
    const analysisPtr analysis = analysisOf(sampleUnit);
    REQUIRE(analysis);

    REQUIRE(stereocode_analysis_get_free_function_size(analysis.get()) == 1);
    const stereocode_function* function = stereocode_analysis_get_free_function(analysis.get(), 0);
    REQUIRE(function);
    CHECK(textOf(stereocode_function_get_text(function, STEREOCODE_FUNCTION_NAME)) == "twice");
    CHECK(stereocode_function_get_text(function, STEREOCODE_FUNCTION_TYPE_NAME) == nullptr);
    CHECK(textOf(stereocode_function_get_text(function, STEREOCODE_FUNCTION_XPATH)) == "/*/*[2]");
    CHECK(listOf(function, STEREOCODE_FUNCTION_STEREOTYPES) == names{"property"});
    CHECK(listOf(function, STEREOCODE_FUNCTION_PARAMETERS_USED) == names{"v"});
    CHECK(stereocode_function_get_number(function, STEREOCODE_FUNCTION_OBJECT_STATE_USED) == 0);

    const analysisPtr classesOnly = analysisOf(sampleUnit, 0);
    REQUIRE(classesOnly);
    CHECK(stereocode_analysis_get_type_size(classesOnly.get()) == 1);
    CHECK(stereocode_analysis_get_free_function_size(classesOnly.get()) == 0);
    CHECK(stereocode_analysis_get_free_function(classesOnly.get(), 0) == nullptr);
}

TEST_CASE("A fact that the input lacks is a null text or the number -1") {
    const analysisPtr analysis = analysisOf(sampleUnit);
    REQUIRE(analysis);
    const stereocode_type* type = stereocode_analysis_get_type(analysis.get(), 0);
    const stereocode_function* method = stereocode_type_get_method(type, 0);

    // The sample holds no positions of srcml --position
    CHECK(stereocode_type_get_number(type, STEREOCODE_TYPE_LINE) == -1);
    CHECK(stereocode_function_get_number(method, STEREOCODE_FUNCTION_LINE) == -1);
    CHECK(stereocode_function_get_number(method, STEREOCODE_FUNCTION_END_LINE) == -1);
}

TEST_CASE("A record, a fact, or a position that does not exist gives nothing") {
    const analysisPtr analysis = analysisOf(sampleUnit);
    REQUIRE(analysis);
    const stereocode_type* type = stereocode_analysis_get_type(analysis.get(), 0);
    const stereocode_function* method = stereocode_type_get_method(type, 0);

    CHECK(stereocode_analysis_get_type(analysis.get(), 1) == nullptr);
    CHECK(stereocode_analysis_get_type(nullptr, 0) == nullptr);
    CHECK(stereocode_analysis_get_type_size(nullptr) == 0);
    CHECK(stereocode_type_get_method(type, 1) == nullptr);
    CHECK(stereocode_type_get_element_xpath(type, 1) == nullptr);
    CHECK(stereocode_type_get_element_unit(type, 1) == -1);
    CHECK(stereocode_type_get_list_item(type, STEREOCODE_TYPE_STEREOTYPES, 3) == nullptr);
    CHECK(stereocode_function_get_list_item(method, STEREOCODE_FUNCTION_STEREOTYPES, 1) == nullptr);

    CHECK(stereocode_type_get_text(nullptr, STEREOCODE_TYPE_NAME) == nullptr);
    CHECK(stereocode_type_get_number(nullptr, STEREOCODE_TYPE_LINE) == -1);
    CHECK(stereocode_type_get_list_size(nullptr, STEREOCODE_TYPE_STEREOTYPES) == 0);
    CHECK(stereocode_function_get_text(nullptr, STEREOCODE_FUNCTION_NAME) == nullptr);
    CHECK(stereocode_function_get_number(nullptr, STEREOCODE_FUNCTION_LINE) == -1);
    CHECK(stereocode_function_get_list_size(nullptr, STEREOCODE_FUNCTION_STEREOTYPES) == 0);

    CHECK(stereocode_type_get_text(type, static_cast<stereocode_type_text>(99)) == nullptr);
    CHECK(stereocode_type_get_number(type, static_cast<stereocode_type_number>(99)) == -1);
    CHECK(stereocode_type_get_list_size(type, static_cast<stereocode_type_list>(99)) == 0);
    CHECK(stereocode_function_get_text(method, static_cast<stereocode_function_text>(99)) == nullptr);
    CHECK(stereocode_function_get_number(method, static_cast<stereocode_function_number>(99)) == -1);
    CHECK(stereocode_function_get_list_size(method, static_cast<stereocode_function_list>(99)) == 0);
}

TEST_CASE("A failed analysis returns null and keeps its reason for the thread") {
    CHECK(stereocode_analyze_filename("no_such_archive.xml", nullptr) == nullptr);
    CHECK(textOf(stereocode_error_string()).find("no_such_archive.xml") != std::string::npos);

    const std::string text = "not srcML";
    CHECK(stereocode_analyze_memory(text.data(), text.size(), nullptr) == nullptr);
    CHECK(textOf(stereocode_error_string()).find("the srcML document") != std::string::npos);

    const optionsPtr options = optionsWith(0);
    REQUIRE(stereocode_options_set_user_list_file(options.get(), STEREOCODE_USER_LIST_PRIMITIVES, "no_such_list.txt") == STEREOCODE_STATUS_OK);
    CHECK(stereocode_analyze_memory(sampleUnit.data(), sampleUnit.size(), options.get()) == nullptr);
    CHECK(textOf(stereocode_error_string()).find("no_such_list.txt") != std::string::npos);

    // Without the file, the same options give an analysis
    REQUIRE(stereocode_options_set_user_list_file(options.get(), STEREOCODE_USER_LIST_PRIMITIVES, nullptr) == STEREOCODE_STATUS_OK);
    CHECK(analysisPtr(stereocode_analyze_memory(sampleUnit.data(), sampleUnit.size(), options.get())));
}

TEST_CASE("An argument that is null or out of range is invalid") {
    const optionsPtr options = optionsWith(0);
    const analysisPtr analysis = analysisOf(sampleUnit);
    REQUIRE(analysis);
    char*       buffer = nullptr;
    std::size_t size   = 0;

    CHECK(stereocode_analyze_filename(nullptr, nullptr) == nullptr);
    CHECK(stereocode_analyze_memory(nullptr, 0, nullptr) == nullptr);
    CHECK(stereocode_analyze_FILE(nullptr, nullptr) == nullptr);
    CHECK(stereocode_analyze_archive(nullptr, nullptr) == nullptr);
    CHECK(textOf(stereocode_error_string()) == "the archive is null");

    CHECK(stereocode_options_enable(nullptr, STEREOCODE_OPTION_STRUCTS) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_options_enable(options.get(), 1u << 9) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_options_disable(options.get(), 1u << 9) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_options_set_threads(options.get(), STEREOCODE_MAX_THREADS + 1) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_options_set_threads(options.get(), STEREOCODE_MAX_THREADS) == STEREOCODE_STATUS_OK);
    CHECK(stereocode_options_set_threads(options.get(), 0) == STEREOCODE_STATUS_OK);
    CHECK(stereocode_options_set_large_class_threshold(options.get(), -1) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_options_set_large_class_threshold(options.get(), 0) == STEREOCODE_STATUS_OK);
    CHECK(stereocode_options_set_user_list_file(options.get(), static_cast<stereocode_user_list>(99), "list.txt") == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_options_set_warning_handler(nullptr, nullptr, nullptr) == STEREOCODE_STATUS_INVALID_ARGUMENT);

    CHECK(stereocode_analysis_write_archive_filename(analysis.get(), nullptr) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_analysis_write_archive_memory(nullptr, &buffer, &size) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_analysis_write_archive_memory(analysis.get(), nullptr, &size) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_analysis_write_archive_FILE(analysis.get(), nullptr) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_analysis_write_archive(analysis.get(), nullptr) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_analysis_write_report_memory(analysis.get(), static_cast<stereocode_report>(99), &buffer, &size) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_analysis_write_report_FILE(analysis.get(), STEREOCODE_REPORT_JSON, nullptr) == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(stereocode_analysis_write_report_filename(nullptr, STEREOCODE_REPORT_JSON, "report.json") == STEREOCODE_STATUS_INVALID_ARGUMENT);
    CHECK(buffer == nullptr);
}

TEST_CASE("The output archive holds the stereotypes in memory, on a stream, and in a file") {
    const analysisPtr analysis = analysisOf(sampleUnit);
    REQUIRE(analysis);

    const std::string archive = archiveOf(analysis.get());
    CHECK(archive.find(R"(xmlns:st="http://www.srcML.org/srcML/stereotype")") != std::string::npos);
    CHECK(occurrences(archive, labeledClass) == 1);
    CHECK(occurrences(archive, labeledMethod) == 1);
    CHECK(occurrences(archive, labeledFunction) == 1);

    std::FILE* stream = std::tmpfile();
    REQUIRE(stream);
    CHECK(stereocode_analysis_write_archive_FILE(analysis.get(), stream) == STEREOCODE_STATUS_OK);
    CHECK(contentOf(stream) == archive);
    std::fclose(stream);

    const temporaryFile file("stereocode_c_interface_archive.xml");
    CHECK(stereocode_analysis_write_archive_filename(analysis.get(), file.path.string().c_str()) == STEREOCODE_STATUS_OK);
    CHECK(contentOf(file.path) == archive);
    CHECK(file.otherFiles().empty());
}

TEST_CASE("The output archive of an analysis without the option for free functions leaves the free functions unlabeled") {
    const analysisPtr analysis = analysisOf(sampleUnit, 0);
    REQUIRE(analysis);

    const std::string archive = archiveOf(analysis.get());
    CHECK(occurrences(archive, labeledClass) == 1);
    CHECK(occurrences(archive, "st:stereotype=") == 2);
}

TEST_CASE("The option for comments adds a comment before each labeled element of the output archive") {
    const analysisPtr analysis = analysisOf(sampleUnit, STEREOCODE_OPTION_FREE_FUNCTIONS | STEREOCODE_OPTION_COMMENTS);
    REQUIRE(analysis);

    const std::string archive = archiveOf(analysis.get());
    CHECK(archive.find("// @stereotype data-provider data-class small-class") != std::string::npos);
    CHECK(archive.find("// @stereotype get") != std::string::npos);
}

TEST_CASE("A file that is the input of an analysis may receive the output archive of that analysis") {
    const temporaryFile file("stereocode_c_interface_input.xml");
    std::ofstream(file.path, std::ios::binary) << sampleUnit;

    const analysisPtr analysis(stereocode_analyze_filename(file.path.string().c_str(), optionsWith(STEREOCODE_OPTION_FREE_FUNCTIONS).get()));
    REQUIRE(analysis);
    CHECK(stereocode_analysis_write_archive_filename(analysis.get(), file.path.string().c_str()) == STEREOCODE_STATUS_OK);
    CHECK(contentOf(file.path) == archiveOf(analysisOf(sampleUnit).get()));
}

TEST_CASE("An analysis writes no further archive once its output archive replaced its input file") {
    const temporaryFile file("stereocode_c_interface_replaced.xml");
    std::ofstream(file.path, std::ios::binary) << sampleUnit;
    const std::string name = file.path.string();

    const analysisPtr analysis(stereocode_analyze_filename(name.c_str(), optionsWith(STEREOCODE_OPTION_FREE_FUNCTIONS | STEREOCODE_OPTION_COMMENTS).get()));
    REQUIRE(analysis);
    REQUIRE(stereocode_analysis_write_archive_filename(analysis.get(), name.c_str()) == STEREOCODE_STATUS_OK);
    const std::string replaced = contentOf(file.path);

    char*       buffer = nullptr;
    std::size_t size   = 0;
    CHECK(stereocode_analysis_write_archive_memory(analysis.get(), &buffer, &size) == STEREOCODE_STATUS_ERROR);
    CHECK(textOf(stereocode_error_string()) == "the input file " + name + " was replaced by an output archive of this analysis");
    CHECK(buffer == nullptr);
    CHECK(stereocode_analysis_write_archive_filename(analysis.get(), name.c_str()) == STEREOCODE_STATUS_ERROR);
    CHECK(contentOf(file.path) == replaced);

    // The records and the reports need no second read of the input
    CHECK(stereocode_analysis_get_type_size(analysis.get()) == 1);
    CHECK(reportOf(analysis.get(), STEREOCODE_REPORT_CSV_TYPES) == reportOf(analysisOf(sampleUnit).get(), STEREOCODE_REPORT_CSV_TYPES));
}

#ifndef _WIN32
TEST_CASE("An analysis reads an input file that gives its bytes only once, such as a named pipe") {
    const temporaryFile pipe("stereocode_c_interface_pipe.xml");
    REQUIRE(mkfifo(pipe.path.c_str(), 0600) == 0);
    std::thread writer([&pipe] { std::ofstream(pipe.path, std::ios::binary) << sampleArchive; });

    const analysisPtr fromPipe(stereocode_analyze_filename(pipe.path.c_str(), optionsWith(STEREOCODE_OPTION_FREE_FUNCTIONS).get()));
    // A reader of the pipe releases a writer that still waits for one
    const int reader = open(pipe.path.c_str(), O_RDONLY | O_NONBLOCK);
    writer.join();
    close(reader);
    REQUIRE(fromPipe);
    const analysisPtr fromMemory = analysisOf(sampleArchive);
    REQUIRE(fromMemory);

    CHECK(reportOf(fromPipe.get(), STEREOCODE_REPORT_JSON) == reportOf(fromMemory.get(), STEREOCODE_REPORT_JSON));
    CHECK(archiveOf(fromPipe.get()) == archiveOf(fromMemory.get()));
}
#endif

TEST_CASE("An analysis of a stream equals the analysis of its document") {
    std::FILE* stream = std::tmpfile();
    REQUIRE(stream);
    REQUIRE(std::fwrite(sampleArchive.data(), 1, sampleArchive.size(), stream) == sampleArchive.size());
    std::rewind(stream);

    const analysisPtr fromStream(stereocode_analyze_FILE(stream, optionsWith(STEREOCODE_OPTION_FREE_FUNCTIONS).get()));
    std::fclose(stream);
    REQUIRE(fromStream);
    const analysisPtr fromMemory = analysisOf(sampleArchive);
    REQUIRE(fromMemory);

    CHECK(reportOf(fromStream.get(), STEREOCODE_REPORT_JSON) == reportOf(fromMemory.get(), STEREOCODE_REPORT_JSON));
    CHECK(archiveOf(fromStream.get()) == archiveOf(fromMemory.get()));
}

TEST_CASE("An analysis of an archive that libsrcml opened equals the analysis of its document") {
    for (const std::string* document : {&sampleUnit, &sampleArchive}) {
        srcml_archive* input = srcml_archive_create();
        REQUIRE(srcml_archive_read_open_memory(input, document->data(), document->size()) == SRCML_STATUS_OK);
        const analysisPtr fromArchive(stereocode_analyze_archive(input, optionsWith(STEREOCODE_OPTION_FREE_FUNCTIONS).get()));
        srcml_archive_close(input);
        srcml_archive_free(input);
        REQUIRE(fromArchive);
        const analysisPtr fromMemory = analysisOf(*document);
        REQUIRE(fromMemory);

        CHECK(reportOf(fromArchive.get(), STEREOCODE_REPORT_JSON) == reportOf(fromMemory.get(), STEREOCODE_REPORT_JSON));
        CHECK(archiveOf(fromArchive.get()) == archiveOf(fromMemory.get()));
    }
}

TEST_CASE("An archive of libsrcml that gives no unit is a failed analysis") {
    srcml_archive* unopened = srcml_archive_create();
    CHECK(stereocode_analyze_archive(unopened, nullptr) == nullptr);
    CHECK(textOf(stereocode_error_string()) == "the srcML archive gives no unit, since it holds none, is not open for reading, or was read to its end");
    srcml_archive_free(unopened);

    srcml_archive* finished = srcml_archive_create();
    REQUIRE(srcml_archive_read_open_memory(finished, sampleArchive.data(), sampleArchive.size()) == SRCML_STATUS_OK);
    for (srcml_unit* unit = srcml_archive_read_unit(finished); unit; unit = srcml_archive_read_unit(finished)) srcml_unit_free(unit);
    CHECK(stereocode_analyze_archive(finished, nullptr) == nullptr);
    srcml_archive_close(finished);
    srcml_archive_free(finished);
}

TEST_CASE("An analysis of an archive that libsrcml read in part numbers the remaining units from one") {
    srcml_archive* input = srcml_archive_create();
    REQUIRE(srcml_archive_read_open_memory(input, sampleArchive.data(), sampleArchive.size()) == SRCML_STATUS_OK);
    srcml_unit_free(srcml_archive_read_unit(input));
    const analysisPtr analysis(stereocode_analyze_archive(input, optionsWith(STEREOCODE_OPTION_FREE_FUNCTIONS).get()));
    srcml_archive_close(input);
    srcml_archive_free(input);
    REQUIRE(analysis);

    CHECK(stereocode_analysis_get_type_size(analysis.get()) == 0);
    REQUIRE(stereocode_analysis_get_free_function_size(analysis.get()) == 1);
    const stereocode_function* twice = stereocode_analysis_get_free_function(analysis.get(), 0);
    CHECK(textOf(stereocode_function_get_text(twice, STEREOCODE_FUNCTION_FILENAME)) == "twice.cpp");
    CHECK(stereocode_function_get_number(twice, STEREOCODE_FUNCTION_UNIT) == 1);
}

TEST_CASE("An archive that libsrcml opened for one solitary unit takes only an analysis of one unit") {
    for (const std::string* document : {&sampleUnit, &sampleArchive}) {
        const analysisPtr analysis = analysisOf(*document);
        REQUIRE(analysis);

        char*       buffer = nullptr;
        std::size_t size   = 0;
        srcml_archive* output = srcml_archive_create();
        REQUIRE(srcml_archive_enable_solitary_unit(output) == SRCML_STATUS_OK);
        REQUIRE(srcml_archive_write_open_memory(output, &buffer, &size) == SRCML_STATUS_OK);
        const int status = stereocode_analysis_write_archive(analysis.get(), output);
        const std::string reason = textOf(stereocode_error_string());
        srcml_archive_close(output);
        srcml_archive_free(output);
        const std::string archive = buffer ? std::string(buffer, size) : "";
        srcml_memory_free(buffer);

        if (document == &sampleUnit) {
            CHECK(status == STEREOCODE_STATUS_OK);
            CHECK(occurrences(archive, "<unit ") == 1);
            CHECK(occurrences(archive, labeledClass) == 1);
        }
        else {
            CHECK(status == STEREOCODE_STATUS_ERROR);
            CHECK(reason == "the archive takes one solitary unit, and the analysis holds 2 units");
            CHECK(occurrences(archive, "<unit ") == 0);
        }
    }
}

TEST_CASE("The units of an analysis go with their stereotypes into an archive that libsrcml opened for writing") {
    const analysisPtr analysis = analysisOf(sampleArchive);
    REQUIRE(analysis);

    char*       buffer = nullptr;
    std::size_t size   = 0;
    srcml_archive* output = srcml_archive_create();
    REQUIRE(srcml_archive_write_open_memory(output, &buffer, &size) == SRCML_STATUS_OK);
    CHECK(stereocode_analysis_write_archive(analysis.get(), output) == STEREOCODE_STATUS_OK);
    // The archive stays open for the caller, who may add units and closes it
    CHECK(stereocode_analysis_write_archive(analysis.get(), output) == STEREOCODE_STATUS_OK);
    srcml_archive_close(output);
    srcml_archive_free(output);
    REQUIRE(buffer);
    const std::string archive(buffer, size);
    srcml_memory_free(buffer);

    CHECK(occurrences(archive, R"(filename="a.cpp")") == 2);
    CHECK(occurrences(archive, R"(filename="twice.cpp")") == 2);
    CHECK(occurrences(archive, labeledClass) == 2);
    CHECK(occurrences(archive, labeledMethod) == 2);
    CHECK(occurrences(archive, labeledFunction) == 2);
}

TEST_CASE("Each report goes to memory, to a stream, and to a file") {
    const analysisPtr analysis = analysisOf(sampleUnit);
    REQUIRE(analysis);

    const std::string csv = reportOf(analysis.get(), STEREOCODE_REPORT_CSV_TYPES);
    CHECK(csv == "type_name,type_stereotype,function_name,function_stereotype\n"
                 "\"A\",\"data-provider data-class small-class\",\"getX\",\"get\"\n");

    std::FILE* stream = std::tmpfile();
    REQUIRE(stream);
    CHECK(stereocode_analysis_write_report_FILE(analysis.get(), STEREOCODE_REPORT_CSV_TYPES, stream) == STEREOCODE_STATUS_OK);
    CHECK(contentOf(stream) == csv);
    std::fclose(stream);

    const temporaryFile file("stereocode_c_interface_report.csv");
    CHECK(stereocode_analysis_write_report_filename(analysis.get(), STEREOCODE_REPORT_CSV_TYPES, file.path.string().c_str()) == STEREOCODE_STATUS_OK);
    CHECK(contentOf(file.path) == csv);
    CHECK(file.otherFiles().empty());
}

TEST_CASE("A file writer leaves the other files of the folder as they are") {
    const analysisPtr analysis = analysisOf(sampleUnit);
    REQUIRE(analysis);

    const temporaryFile file("stereocode_c_interface_neighbor.xml");
    const std::filesystem::path neighbor = file.path.string() + ".tmp";
    std::ofstream(neighbor, std::ios::binary) << "kept";

    CHECK(stereocode_analysis_write_archive_filename(analysis.get(), file.path.string().c_str()) == STEREOCODE_STATUS_OK);
    CHECK(stereocode_analysis_write_report_filename(analysis.get(), STEREOCODE_REPORT_JSON, file.path.string().c_str()) == STEREOCODE_STATUS_OK);
    CHECK(contentOf(neighbor) == "kept");
    CHECK(file.otherFiles() == names{neighbor.filename().string()});
}

// Windows refuses to replace a file while another thread replaces it
#ifndef _WIN32
TEST_CASE("Two threads may write one file of an analysis at the same time") {
    const analysisPtr analysis = analysisOf(sampleArchive);
    REQUIRE(analysis);
    const std::string json = reportOf(analysis.get(), STEREOCODE_REPORT_JSON);

    const temporaryFile file("stereocode_c_interface_shared.json");
    const std::string name = file.path.string();
    std::atomic<int> failures{0};
    const auto writeOften = [&analysis, &name, &failures] {
        for (int round = 0; round < 100; ++round)
            if (stereocode_analysis_write_report_filename(analysis.get(), STEREOCODE_REPORT_JSON, name.c_str()) != STEREOCODE_STATUS_OK) ++failures;
    };
    std::thread first(writeOften);
    std::thread second(writeOften);
    first.join();
    second.join();

    CHECK(failures.load() == 0);
    CHECK(contentOf(file.path) == json);
    CHECK(file.otherFiles().empty());
}
#endif

TEST_CASE("The reports give the types, the free functions, and the settings of an analysis") {
    const analysisPtr analysis = analysisOf(sampleUnit);
    REQUIRE(analysis);

    const std::string json = reportOf(analysis.get(), STEREOCODE_REPORT_JSON);
    CHECK(json.find("\"stereocode_version\": \"" + textOf(stereocode_version_string()) + "\"") != std::string::npos);
    CHECK(json.find("\"name\": \"getX\"") != std::string::npos);
    CHECK(json.find("\"name\": \"twice\"") != std::string::npos);

    CHECK(reportOf(analysis.get(), STEREOCODE_REPORT_CSV_FREE_FUNCTIONS) ==
          "type_name,type_stereotype,function_name,function_stereotype\n\"N/A\",\"N/A\",\"twice\",\"property\"\n");
    CHECK(reportOf(analysis.get(), STEREOCODE_REPORT_CSV_TYPES_DETAILED).find("function_data_members_used") != std::string::npos);
    CHECK(reportOf(analysis.get(), STEREOCODE_REPORT_CSV_FREE_FUNCTIONS_DETAILED).find("\"twice(int)\"") != std::string::npos);
    CHECK(reportOf(analysis.get(), STEREOCODE_REPORT_TEXT_TYPES).find("Class Name:") != std::string::npos);
    CHECK(reportOf(analysis.get(), STEREOCODE_REPORT_TEXT_FREE_FUNCTIONS).find("twice") != std::string::npos);

    const std::string settings = reportOf(analysis.get(), STEREOCODE_REPORT_SETTINGS);
    CHECK(settings.find("---Primitives---") != std::string::npos);
    CHECK(settings.find("---Large-Class Threshold---") != std::string::npos);

    // Without the option for free functions, a report of free functions holds its header alone
    const analysisPtr classesOnly = analysisOf(sampleUnit, 0);
    REQUIRE(classesOnly);
    CHECK(reportOf(classesOnly.get(), STEREOCODE_REPORT_CSV_FREE_FUNCTIONS) == "type_name,type_stereotype,function_name,function_stereotype\n");
}

TEST_CASE("The large-class threshold of the options decides the large-class stereotype") {
    const optionsPtr options = optionsWith(0);
    REQUIRE(stereocode_options_set_large_class_threshold(options.get(), 7) == STEREOCODE_STATUS_OK);
    const analysisPtr analysis(stereocode_analyze_memory(sampleUnit.data(), sampleUnit.size(), options.get()));
    REQUIRE(analysis);

    CHECK(reportOf(analysis.get(), STEREOCODE_REPORT_SETTINGS).find("More than 7 methods") != std::string::npos);
}

TEST_CASE("An analysis keeps its options once it exists and gives the same result for any number of threads") {
    optionsPtr options = optionsWith(STEREOCODE_OPTION_FREE_FUNCTIONS);
    REQUIRE(stereocode_options_set_threads(options.get(), 1) == STEREOCODE_STATUS_OK);
    const analysisPtr oneThread(stereocode_analyze_memory(sampleArchive.data(), sampleArchive.size(), options.get()));
    REQUIRE(stereocode_options_set_threads(options.get(), 4) == STEREOCODE_STATUS_OK);
    const analysisPtr fourThreads(stereocode_analyze_memory(sampleArchive.data(), sampleArchive.size(), options.get()));
    options.reset();
    REQUIRE(oneThread);
    REQUIRE(fourThreads);

    CHECK(stereocode_analysis_get_free_function_size(oneThread.get()) == 1);
    CHECK(reportOf(oneThread.get(), STEREOCODE_REPORT_JSON) == reportOf(fourThreads.get(), STEREOCODE_REPORT_JSON));
    CHECK(archiveOf(oneThread.get()) == archiveOf(fourThreads.get()));
}

TEST_CASE("The warning handler receives each warning of an analysis with its context") {
    const std::string empty = declaration + R"(<unit xmlns="http://www.srcML.org/srcML/src" revision="1.0.0"/>)" "\n";
    std::vector<std::string> warnings;
    const optionsPtr options = optionsWith(0);
    REQUIRE(stereocode_options_set_warning_handler(options.get(), collectWarning, &warnings) == STEREOCODE_STATUS_OK);

    const analysisPtr analysis(stereocode_analyze_memory(empty.data(), empty.size(), options.get()));
    REQUIRE(analysis);
    CHECK(warnings == names{"the srcML document holds no unit in C, C++, C#, Java, Python, JavaScript, or TypeScript"});
    CHECK(stereocode_analysis_get_type_size(analysis.get()) == 0);

    // Without a handler, the warnings are dropped
    REQUIRE(stereocode_options_set_warning_handler(options.get(), nullptr, nullptr) == STEREOCODE_STATUS_OK);
    CHECK(analysisPtr(stereocode_analyze_memory(empty.data(), empty.size(), options.get())));
    CHECK(warnings.size() == 1);
}
