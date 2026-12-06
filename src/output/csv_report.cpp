// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file csv_report.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#include "output/csv_report.hpp"
#include "helper_functions.hpp"
#include "output/element_facts.hpp"

namespace stereocode {

namespace {
    const char* const header =
        "type_name,type_stereotype,function_name,function_stereotype\n";

    // The first 22 columns are those of Stereocode 1.0, which scripts of earlier studies read by their positions
    const char* const verboseHeader =
        "type_file_name,type_name,type_stereotype,type_parents,type_inherited_parents,type_unknown_parents,type_inherited_function_signatures,"
        "function_file_name,function_name,function_stereotype,function_line_number,function_signature,function_unit_language,function_parameters_list,"
        "function_return_type,function_specifiers,function_external_calls,function_internal_calls,function_attributes,function_field_used,"
        "function_fields_modified,function_calls_on_fields,"
        "type_kind,type_line_number,type_method_count,type_data_members,"
        "function_end_line_number,function_statement_count,function_parameter_count,function_data_members_used,function_data_members_written,"
        "function_calls_on_data_members,function_parameters_used,function_parameters_written,function_globals_used,function_globals_written,"
        "function_created_objects,function_returns,function_collaborator_types\n";

    constexpr std::size_t typeColumnCount          = 7;
    constexpr std::size_t functionColumnCount      = 15;
    constexpr std::size_t typeExtraColumnCount     = 4;
    constexpr std::size_t functionExtraColumnCount = 13;

    using columns = std::vector<std::string>;

    // Gets a text, or N/A for an empty text
    //
    std::string orNotApplicable(const std::string& text) {
        return text.empty() ? "N/A" : text;
    }

    // Gets a line number, or N/A for an archive without the positions of srcml --position
    //
    std::string lineOrNotApplicable(int line) {
        return line != -1 ? std::to_string(line) : "N/A";
    }

    // Gets the items of a list with a separator between them
    //
    std::string joined(const std::vector<std::string>& list, char separator = ' ') {
        std::string text;
        for (const std::string& item : list) {
            if (&item != &list.front()) text += separator;
            text += item;
        }
        return text;
    }

    // Gets the items of a list separated by spaces, or N/A for an empty list
    //
    std::string listOrNotApplicable(const std::vector<std::string>& list) {
        return orNotApplicable(joined(list));
    }

    std::string trueOrFalse(bool fact) {
        return fact ? "True" : "False";
    }

    // Gets the two columns of a type in the plain report, or N/A in each for the rows of the free functions
    //
    columns typeColumns(const typeModel* type) {
        if (!type) return columns(2, "N/A");
        return {type->getName().empty() ? "N/A" : type->getName()[0], type->getStereotypesString()};
    }

    // Gets the two columns of a function in the plain report, or N/A in each for the row of a type without methods
    //
    columns functionColumns(const functionModel* function) {
        if (!function) return columns(2, "N/A");
        return {orNotApplicable(function->getReportName()), function->getStereotypesString()};
    }

    // Gets the type columns of Stereocode 1.0 in the verbose report, or N/A in every column for the rows of free functions outside types
    //
    columns typeColumns(const typeFacts* type) {
        if (!type) return columns(typeColumnCount, "N/A");
        return {orNotApplicable(type->fileName),
                orNotApplicable(type->name),
                listOrNotApplicable(type->stereotypes),
                listOrNotApplicable(type->parents),
                listOrNotApplicable(type->inheritedParents),
                trueOrFalse(type->unknownParent),
                listOrNotApplicable(type->inheritedMethodSignatures)};
    }

    // Gets the columns of a type that follow the columns of Stereocode 1.0
    //
    columns typeExtraColumns(const typeFacts* type) {
        if (!type) return columns(typeExtraColumnCount, "N/A");
        return {orNotApplicable(type->kind),
                lineOrNotApplicable(type->line),
                std::to_string(type->methodCount),
                listOrNotApplicable(type->dataMembers)};
    }

    // Gets the function columns of Stereocode 1.0 in the verbose report, or N/A in every column for the row of a type without methods
    // A semicolon separates the attributes, since an attribute may hold spaces
    //
    columns functionColumns(const functionFacts* function) {
        if (!function) return columns(functionColumnCount, "N/A");
        return {orNotApplicable(function->fileName),
                orNotApplicable(function->name),
                joined(function->stereotypes),
                lineOrNotApplicable(function->line),
                orNotApplicable(function->signature),
                orNotApplicable(function->language),
                orNotApplicable(function->parameterList),
                orNotApplicable(function->returnType),
                listOrNotApplicable(function->specifiers),
                listOrNotApplicable(function->callsToOtherCode),
                listOrNotApplicable(function->callsToOwnType),
                orNotApplicable(joined(function->attributes, ';')),
                trueOrFalse(function->objectStateUsed),
                trueOrFalse(!function->dataMembersWritten.empty()),
                trueOrFalse(!function->callsOnDataMembers.empty())};
    }

    // Gets the columns of a function that follow the columns of Stereocode 1.0
    //
    columns functionExtraColumns(const functionFacts* function) {
        if (!function) return columns(functionExtraColumnCount, "N/A");
        return {lineOrNotApplicable(function->endLine),
                std::to_string(function->statementCount),
                std::to_string(function->parameterCount),
                listOrNotApplicable(function->dataMembersUsed),
                listOrNotApplicable(function->dataMembersWritten),
                listOrNotApplicable(function->callsOnDataMembers),
                listOrNotApplicable(function->parametersUsed),
                listOrNotApplicable(function->parametersWritten),
                listOrNotApplicable(function->globalsUsed),
                listOrNotApplicable(function->globalsWritten),
                listOrNotApplicable(function->createdObjects),
                listOrNotApplicable(function->returns),
                listOrNotApplicable(function->collaboratorTypes)};
    }

    // Writes one row with the given columns
    //
    void writeRow(const textSink& report, std::initializer_list<columns> parts) {
        std::string row;
        for (const columns& part : parts) {
            for (const std::string& column : part) {
                if (!row.empty()) row += ',';
                row += HELPERS::escapeCSV(column);
            }
        }
        report(row + '\n');
    }

    // Writes a row of the plain report, with the columns of the type before those of the function
    //
    void writePlainRow(const textSink& report, const typeModel* type, const functionModel* function) {
        writeRow(report, {typeColumns(type), functionColumns(function)});
    }

    // Writes a row of the verbose report, with the type columns before the function columns as in Stereocode 1.0 and the further columns
    // of the type and the function after them
    //
    void writeVerboseRow(const textSink& report, const typeFacts* type, const functionFacts* function) {
        writeRow(report, {typeColumns(type), functionColumns(function), typeExtraColumns(type), functionExtraColumns(function)});
    }
}

// Writes the header and a row for each method of each type, or one row for a type without methods, in the order of the types
//
void writeTypeCsv(const std::vector<const typeModel*>& types, bool verbose, const textSink& report) {
    report(verbose ? verboseHeader : header);
    for (const typeModel* type : types) {
        if (!verbose) {
            if (type->getMethods().empty()) writePlainRow(report, type, nullptr);
            for (const functionModel& method : type->getMethods()) writePlainRow(report, type, &method);
            continue;
        }

        const typeFacts typeRow = factsOf(*type);
        if (type->getMethods().empty()) writeVerboseRow(report, &typeRow, nullptr);
        for (const functionModel& method : type->getMethods()) {
            const functionFacts methodRow = factsOf(method, type);
            writeVerboseRow(report, &typeRow, &methodRow);
        }
    }
}

// Writes the header and a row for each free function, where the verbose report gives the type of a static method among all the types of the run
//
void writeFreeFunctionCsv(const std::vector<const functionModel*>& functions, const std::vector<typeModel>& types, bool verbose,
                          const textSink& report) {
    report(verbose ? verboseHeader : header);
    for (const functionModel* function : functions) {
        if (!verbose) {
            writePlainRow(report, nullptr, function);
            continue;
        }

        const typeModel* holder = enclosingType(*function, types);
        const functionFacts functionRow = factsOf(*function, holder);
        if (holder) {
            const typeFacts typeRow = factsOf(*holder);
            writeVerboseRow(report, &typeRow, &functionRow);
        }
        else {
            writeVerboseRow(report, nullptr, &functionRow);
        }
    }
}

}  // namespace stereocode
