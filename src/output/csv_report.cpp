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
#include "output/output_names.hpp"
#include "model/qualified_name.hpp"
#include "rules/stereotype_rules.hpp"

#include <algorithm>
#include <iterator>
#include <set>
#include <unordered_set>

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

    // Gets the items of a list separated by spaces, or N/A for an empty list
    //
    template <typename items>
    std::string listOrNotApplicable(const items& list) {
        std::string text;
        for (const std::string& item : list) text += (text.empty() ? "" : " ") + item;
        return orNotApplicable(text);
    }

    // Gets the signatures of calls in the order of the code, separated by spaces, or N/A without calls
    //
    std::string callsOrNotApplicable(std::vector<const callModel*> calls) {
        std::stable_sort(calls.begin(), calls.end(), [](const callModel* a, const callModel* b) { return a->getPosition() < b->getPosition(); });
        std::vector<std::string> signatures;
        for (const callModel* call : calls) signatures.push_back(call->getSignature());
        return listOrNotApplicable(signatures);
    }

    // Gets pointers to the calls of lists
    //
    std::vector<const callModel*> callsOf(std::initializer_list<const std::vector<callModel>*> lists) {
        std::vector<const callModel*> calls;
        for (const std::vector<callModel>* list : lists)
            for (const callModel& call : *list) calls.push_back(&call);
        return calls;
    }

    // Gets the calls to other code: every call of the function but the calls to its own type, the calls on its data members, and the calls
    // that create objects, which columns of their own list
    //
    std::vector<const callModel*> callsToOtherCode(const functionModel& function) {
        std::unordered_set<int> listedElsewhere;
        for (const std::vector<callModel>* calls : {&function.getFunctionCalls(), &function.getInheritedCalls(), &function.getDataMemberCalls(),
                                                    &function.getNewConstructorCalls()})
            for (const callModel& call : *calls) listedElsewhere.insert(call.getPosition());

        std::vector<const callModel*> calls;
        for (const callModel& call : function.getEveryCall())
            if (listedElsewhere.count(call.getPosition()) == 0) calls.push_back(&call);
        return calls;
    }

    // Gets the classes of the objects that the function creates, with new or by a call of a class, in the order of the code
    //
    std::string createdObjectsOrNotApplicable(const functionModel& function) {
        std::vector<const callModel*> calls = callsOf({&function.getNewConstructorCalls()});
        std::stable_sort(calls.begin(), calls.end(), [](const callModel* a, const callModel* b) { return a->getPosition() < b->getPosition(); });
        std::vector<std::string> classes;
        for (const callModel* call : calls) classes.push_back(withoutGenericArguments(call->getName()[3]));
        return listOrNotApplicable(classes);
    }

    // Gets what the returns of the function give back: a data member, the object itself, a created object, a parameter, or another expression
    //
    std::string returnsOrNotApplicable(const functionModel& function) {
        std::vector<std::string> kinds;
        if (function.hasSimpleReturn())                                                    kinds.emplace_back("data-member");
        if (function.isObjectReturned())                                                   kinds.emplace_back("object");
        if (function.isNewReturned() || function.isVariableCreatedAndReturnedWithNew())    kinds.emplace_back("created-object");
        if (function.isParameterReturned())                                                kinds.emplace_back("parameter");
        if (function.hasComplexReturn() || function.hasParameterComplexReturn())           kinds.emplace_back("expression");
        return listOrNotApplicable(kinds);
    }

    // Gets the type columns of a type, or N/A in every column for the rows of free functions outside types
    // The file of a type is the file of its first part, and the verbose name of a nested type holds the types around it without generic arguments
    //
    columns typeColumns(const typeModel* type, bool verbose) {
        if (!type) return columns(verbose ? typeColumnCount : 2, "N/A");

        const std::vector<std::string>& name = type->getName();
        if (!verbose) return {name.empty() ? "N/A" : name[0], type->getStereotypesString()};

        const bool inheritsSignatures = !type->getInheritedMethodSignatures().empty() || !type->getInheritedDeclMethodSignatures().empty();
        return {type->getPartFileNames().empty() ? "N/A" : orNotApplicable(type->getPartFileNames().front()),
                name.empty() ? "N/A" : withoutGenericArguments(name[1]),
                orNotApplicable(type->getStereotypesString()),
                type->getParentNames().empty() ? "N/A" : type->getParentsString(false),
                type->getInheritedParentNames().empty() ? "N/A" : type->getParentsString(true),
                type->hasUnknownParent() ? "True" : "False",
                inheritsSignatures ? type->getInheritedMethodSignaturesString() : "N/A"};
    }

    // Gets the columns of a type that follow the columns of Stereocode 1.0, where the method count is the count of the type stereotype rules
    //
    columns typeExtraColumns(const typeModel* type) {
        if (!type) return columns(typeExtraColumnCount, "N/A");
        return {orNotApplicable(type->getStructure()),
                lineOrNotApplicable(type->getLineNumber()),
                std::to_string(countedMethods(type->getMethods())),
                listOrNotApplicable(type->dataMemberNames())};
    }

    // Gets the function columns of a function, or N/A in every column for the row of a type without methods
    // The name is the name of the function without its type, namespaces, and generic arguments, as in the signatures, and a C# accessor
    // takes the name of its property, as Count.get
    //
    columns functionColumns(const functionModel* function, bool verbose) {
        if (!function) return columns(verbose ? functionColumnCount : 2, "N/A");

        const std::string name = orNotApplicable(function->getReportName());
        if (!verbose) return {name, function->getStereotypesString()};

        return {orNotApplicable(function->getFileName()),
                name,
                function->getStereotypesString(),
                lineOrNotApplicable(function->getLineNumber()),
                orNotApplicable(function->getReportSignature()),
                orNotApplicable(function->getUnitLanguage()),
                orNotApplicable(function->getParametersList()),
                orNotApplicable(function->getReportReturnType()),
                orNotApplicable(function->getSpecifiersString()),
                callsOrNotApplicable(callsToOtherCode(*function)),
                callsOrNotApplicable(callsOf({&function->getFunctionCalls(), &function->getInheritedCalls()})),
                orNotApplicable(function->getAttributesOrAnnotationsString()),
                function->isFieldUsed() ? "True" : "False",
                function->getFieldsModifiedCount() > 0 ? "True" : "False",
                function->getDataMemberCalls().empty() ? "False" : "True"};
    }

    // Gets the last name of a qualified type name without its generic arguments, as Inner of Outer::Inner<T>
    //
    std::string simpleTypeName(const std::string& typeName) {
        const std::string name = withoutGenericArguments(typeName);
        const std::size_t separator = name.find_last_of(".:");
        return separator == std::string::npos ? name : name.substr(separator + 1);
    }

    // Gets the types of other classes that make a function a collaborator, without the type that holds the function, which the model of a
    // static method takes for another class
    //
    std::set<std::string> collaboratorTypesOf(const functionModel& function, const typeModel* type) {
        std::set<std::string> types = function.getCollaboratorTypes();
        if (!type || type->getName().empty()) return types;

        const std::string own = simpleTypeName(type->getName()[1]);
        for (auto it = types.begin(); it != types.end();) it = simpleTypeName(*it) == own ? types.erase(it) : std::next(it);
        return types;
    }

    // Gets the columns of a function that follow the columns of Stereocode 1.0, given the type that holds the function, if any
    //
    columns functionExtraColumns(const functionModel* function, const typeModel* type) {
        if (!function) return columns(functionExtraColumnCount, "N/A");

        const variableUses& uses = function->getVariableUses();
        return {lineOrNotApplicable(function->getEndLineNumber()),
                std::to_string(function->getNonCommentStatementsCount()),
                std::to_string(function->getParameterCount()),
                listOrNotApplicable(uses.dataMembersUsed),
                listOrNotApplicable(uses.dataMembersWritten),
                callsOrNotApplicable(callsOf({&function->getDataMemberCalls()})),
                listOrNotApplicable(uses.parametersUsed),
                listOrNotApplicable(uses.parametersWritten),
                listOrNotApplicable(uses.globalsUsed),
                listOrNotApplicable(uses.globalsWritten),
                createdObjectsOrNotApplicable(*function),
                returnsOrNotApplicable(*function),
                listOrNotApplicable(collaboratorTypesOf(*function, type))};
    }

    // Gets the type whose body holds a function, as the class of a static method, by the place of their elements in the unit, or null
    //
    const typeModel* enclosingType(const functionModel& function, const std::vector<typeModel>& types) {
        if (!function.getLocation()) return nullptr;

        const elementLocation& place = *function.getLocation();
        const typeModel* innermost = nullptr;
        std::size_t depth = 0;
        for (const typeModel& type : types) {
            for (const elementLocation& part : type.getLocations()) {
                const bool holds = part.unitNumber == place.unitNumber && part.path.size() < place.path.size() &&
                                   std::equal(part.path.begin(), part.path.end(), place.path.begin());
                if (holds && part.path.size() >= depth) {
                    innermost = &type;
                    depth     = part.path.size();
                }
            }
        }
        return innermost;
    }

    // Writes one row with the given columns
    //
    void writeRow(stagedFile& report, std::initializer_list<const columns*> parts) {
        std::string row;
        for (const columns* part : parts) {
            for (const std::string& column : *part) {
                if (!row.empty()) row += ',';
                row += HELPERS::escapeCSV(column);
            }
        }
        report.write(row + '\n');
    }

    // Writes the row of a function, or of a type without methods, with the type columns before the function columns as in Stereocode 1.0
    // and the further columns of the type and the function after them
    //
    void writeRow(stagedFile& report, const typeModel* type, const functionModel* function, bool verbose) {
        const columns typePart     = typeColumns(type, verbose);
        const columns functionPart = functionColumns(function, verbose);
        if (!verbose) {
            writeRow(report, {&typePart, &functionPart});
            return;
        }
        const columns typeExtra     = typeExtraColumns(type);
        const columns functionExtra = functionExtraColumns(function, type);
        writeRow(report, {&typePart, &functionPart, &typeExtra, &functionExtra});
    }
}

// Creates the reports beside the srcML output archive, so that a report that cannot be written stops the run before any work
//
csvReports::csvReports(const std::string& outputFile, bool freeFunctions, bool verbose_) :
    verbose{verbose_}, typeReport{reportNamesFor(outputFile, ".csv").types} {
    typeReport.write(verbose ? verboseHeader : header);
    if (freeFunctions) {
        freeFunctionReport.emplace(reportNamesFor(outputFile, ".csv").freeFunctions);
        freeFunctionReport->write(verbose ? verboseHeader : header);
    }
}

// Writes a row for each method of each type, or one row for a type without methods, in the order of the types
//
void csvReports::writeTypes(const std::vector<const typeModel*>& types) {
    for (const typeModel* type : types) {
        if (type->getMethods().empty()) writeRow(typeReport, type, nullptr, verbose);
        for (const functionModel& method : type->getMethods()) writeRow(typeReport, type, &method, verbose);
    }
}

// Writes a row for each free function, when the reports include the free functions, where the verbose report gives the type of a static
// method among all the types of the run
//
void csvReports::writeFreeFunctions(const std::vector<functionModel>& functions, const std::vector<typeModel>& types) {
    if (!freeFunctionReport) return;

    for (const functionModel& function : functions)
        writeRow(*freeFunctionReport, verbose ? enclosingType(function, types) : nullptr, &function, verbose);
}

// Completes the reports in their temporary files
//
void csvReports::close() {
    typeReport.close();
    if (freeFunctionReport) freeFunctionReport->close();
}

// Moves the complete reports to their files
//
void csvReports::publish() {
    typeReport.publish();
    if (freeFunctionReport) freeFunctionReport->publish();
}
