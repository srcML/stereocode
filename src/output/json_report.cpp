// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file json_report.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#include "output/json_report.hpp"
#include "output/element_facts.hpp"

#include <cstdio>
#include <string_view>
#include <utility>

namespace stereocode {

namespace {
    // Gets a text as a JSON string
    //
    std::string quoted(std::string_view text) {
        std::string json = "\"";
        for (const char character : text) {
            switch (character) {
                case '"':  json += "\\\""; break;
                case '\\': json += "\\\\"; break;
                case '\n': json += "\\n";  break;
                case '\r': json += "\\r";  break;
                case '\t': json += "\\t";  break;
                default:
                    if (static_cast<unsigned char>(character) < 0x20) {
                        char escape[8];
                        std::snprintf(escape, sizeof(escape), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(character)));
                        json += escape;
                    }
                    else {
                        json += character;
                    }
            }
        }
        return json + '"';
    }

    // Gets a text as a JSON string, or null for an empty text
    //
    std::string quotedOrNull(const std::string& text) {
        return text.empty() ? "null" : quoted(text);
    }

    // Gets a line number, or null for an archive without the positions of srcml --position
    //
    std::string lineOrNull(int line) {
        return line != -1 ? std::to_string(line) : "null";
    }

    std::string trueOrFalse(bool fact) {
        return fact ? "true" : "false";
    }

    // Gets a list as a JSON array on one line
    //
    std::string array(const std::vector<std::string>& list) {
        std::string json = "[";
        for (const std::string& item : list) {
            if (&item != &list.front()) json += ", ";
            json += quoted(item);
        }
        return json + ']';
    }

    // Gets the place of an element in the input archive as a JSON object on one line
    //
    std::string place(const elementLocation& element) {
        return "{\"unit\": " + std::to_string(element.unitNumber) + ", \"xpath\": " + quoted(xpathOf(element.path)) + '}';
    }

    // Gets the places of elements as a JSON array on one line
    //
    std::string places(const std::vector<elementLocation>& elements) {
        std::string json = "[";
        for (const elementLocation& element : elements) {
            if (&element != &elements.front()) json += ", ";
            json += place(element);
        }
        return json + ']';
    }

    // A JSON document under construction, with one member or element per line and two spaces for each level
    //
    class jsonDocument {
    public:
        void open(char bracket) {
            text += bracket;
            ++depth;
            empty = true;
        }

        void close(char bracket) {
            --depth;
            if (!empty) startLine();
            text += bracket;
            empty = false;
        }

        void element() {
            if (!empty) text += ',';
            startLine();
            empty = false;
        }

        void member(std::string_view name) {
            element();
            text += quoted(name) + ": ";
        }

        void member(std::string_view name, const std::string& value) {
            member(name);
            text += value;
        }

        std::string take() {
            return std::move(text) + '\n';
        }
    private:
        std::string text;
        int         depth{0};
        bool        empty{true};    // The innermost open object or array holds nothing so far

        void startLine() {
            text += '\n';
            text.append(2 * static_cast<std::size_t>(depth), ' ');
        }
    };

    // Writes a function as an object, where a free function names the type whose body holds it, if any
    //
    void writeFunction(jsonDocument& document, const functionFacts& function, const std::string* holder) {
        document.open('{');
        document.member("name",                  quotedOrNull(function.name));
        document.member("signature",             quotedOrNull(function.signature));
        document.member("stereotypes",           array(function.stereotypes));
        if (holder) document.member("type",      quotedOrNull(*holder));
        document.member("language",              quotedOrNull(function.language));
        document.member("file",                  quotedOrNull(function.fileName));
        document.member("line",                  lineOrNull(function.line));
        document.member("end_line",              lineOrNull(function.endLine));
        document.member("element",               function.element ? place(*function.element) : "null");
        document.member("parameter_list",        quotedOrNull(function.parameterList));
        document.member("parameter_count",       std::to_string(function.parameterCount));
        document.member("return_type",           quotedOrNull(function.returnType));
        document.member("specifiers",            array(function.specifiers));
        document.member("attributes",            array(function.attributes));
        document.member("statement_count",       std::to_string(function.statementCount));
        document.member("object_state_used",     trueOrFalse(function.objectStateUsed));
        document.member("data_members_used",     array(function.dataMembersUsed));
        document.member("data_members_written",  array(function.dataMembersWritten));
        document.member("parameters_used",       array(function.parametersUsed));
        document.member("parameters_written",    array(function.parametersWritten));
        document.member("globals_used",          array(function.globalsUsed));
        document.member("globals_written",       array(function.globalsWritten));
        document.member("calls_to_own_type",     array(function.callsToOwnType));
        document.member("calls_on_data_members", array(function.callsOnDataMembers));
        document.member("calls_to_other_code",   array(function.callsToOtherCode));
        document.member("created_objects",       array(function.createdObjects));
        document.member("returns",               array(function.returns));
        document.member("collaborator_types",    array(function.collaboratorTypes));
        document.close('}');
    }

    // Writes a type with its methods as an object
    //
    void writeType(jsonDocument& document, const typeModel& type) {
        const typeFacts facts = factsOf(type);

        document.open('{');
        document.member("name",                        quotedOrNull(facts.name));
        document.member("kind",                        quotedOrNull(facts.kind));
        document.member("stereotypes",                 array(facts.stereotypes));
        document.member("language",                    quotedOrNull(facts.language));
        document.member("file",                        quotedOrNull(facts.fileName));
        document.member("line",                        lineOrNull(facts.line));
        document.member("elements",                    places(facts.elements));
        document.member("parents",                     array(facts.parents));
        document.member("inherited_parents",           array(facts.inheritedParents));
        document.member("unknown_parent",              trueOrFalse(facts.unknownParent));
        document.member("inherited_method_signatures", array(facts.inheritedMethodSignatures));
        document.member("method_count",                std::to_string(facts.methodCount));
        document.member("data_members",                array(facts.dataMembers));
        document.member("methods");
        document.open('[');
        for (const functionModel& method : type.getMethods()) {
            document.element();
            writeFunction(document, factsOf(method, &type), nullptr);
        }
        document.close(']');
        document.close('}');
    }
}

// Gets the JSON report of types with their methods and of free functions, in the order of the input archive
// A free function names the type whose body holds it, as the class of a static method, among all the types of the run
//
std::string jsonReport(const std::vector<const typeModel*>& types, const std::vector<const functionModel*>& freeFunctions,
                       const std::vector<typeModel>& everyType) {
    jsonDocument document;
    document.open('{');
    document.member("stereocode_version", quoted(STEREOCODE_VERSION));
    document.member("schema_version",     std::to_string(jsonReportSchemaVersion));

    document.member("types");
    document.open('[');
    for (const typeModel* type : types) {
        document.element();
        writeType(document, *type);
    }
    document.close(']');

    document.member("free_functions");
    document.open('[');
    for (const functionModel* function : freeFunctions) {
        const typeModel* holder = enclosingType(*function, everyType);
        const std::string holderName = holder ? reportNameOf(*holder) : "";
        document.element();
        writeFunction(document, factsOf(*function, holder), &holderName);
    }
    document.close(']');

    document.close('}');
    return document.take();
}

}  // namespace stereocode
