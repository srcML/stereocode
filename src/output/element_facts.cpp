// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file element_facts.cpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#include "output/element_facts.hpp"
#include "model/qualified_name.hpp"
#include "model/type_model.hpp"
#include "rules/stereotype_rules.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <set>
#include <unordered_set>
#include <utility>

namespace stereocode {

namespace {
    // Gets the signatures of calls in the order of the code
    //
    std::vector<std::string> signaturesOf(std::vector<const callModel*> calls) {
        std::stable_sort(calls.begin(), calls.end(), [](const callModel* a, const callModel* b) { return a->getPosition() < b->getPosition(); });
        std::vector<std::string> signatures;
        for (const callModel* call : calls) signatures.push_back(call->getSignature());
        return signatures;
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
    // that create objects, which lists of their own hold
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
    // An object without a written class, as of new() in C#, adds no name
    //
    std::vector<std::string> createdObjectsOf(const functionModel& function) {
        std::vector<const callModel*> calls = callsOf({&function.getNewConstructorCalls()});
        std::stable_sort(calls.begin(), calls.end(), [](const callModel* a, const callModel* b) { return a->getPosition() < b->getPosition(); });
        std::vector<std::string> classes;
        for (const callModel* call : calls) {
            std::string name = withoutGenericArguments(call->getName()[3]);
            if (!name.empty()) classes.push_back(std::move(name));
        }
        return classes;
    }

    // Gets what the returns of the function give back: a data member, the object itself, a created object, a parameter, or another expression
    //
    std::vector<std::string> returnsOf(const functionModel& function) {
        std::vector<std::string> kinds;
        if (function.hasSimpleReturn())                                                    kinds.emplace_back("data-member");
        if (function.isObjectReturned())                                                   kinds.emplace_back("object");
        if (function.isNewReturned() || function.isVariableCreatedAndReturnedWithNew())    kinds.emplace_back("created-object");
        if (function.isParameterReturned())                                                kinds.emplace_back("parameter");
        if (function.hasComplexReturn() || function.hasParameterComplexReturn())           kinds.emplace_back("expression");
        return kinds;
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
    std::vector<std::string> collaboratorTypesOf(const functionModel& function, const typeModel* type) {
        std::set<std::string> types = function.getCollaboratorTypes();
        if (type && !type->getName().empty()) {
            const std::string own = simpleTypeName(type->getName()[1]);
            for (auto it = types.begin(); it != types.end();) it = simpleTypeName(*it) == own ? types.erase(it) : std::next(it);
        }
        return {types.begin(), types.end()};
    }

    // Gets a text on one line, with one space for each run of whitespace
    //
    std::string onOneLine(const std::string& text) {
        std::string line;
        bool spaced = false;
        for (const char character : text) {
            const bool space = std::isspace(static_cast<unsigned char>(character)) != 0;
            if (!space || !spaced) line += space ? ' ' : character;
            spaced = space;
        }
        return line;
    }

    // Gets the names of a set in their order
    //
    std::vector<std::string> listOf(const std::set<std::string>& names) {
        return {names.begin(), names.end()};
    }

    // Gets the signatures of the methods that a type inherits, those that its ancestors define before those that they only declare
    // A constructor has no signature to inherit
    //
    std::vector<std::string> inheritedSignaturesOf(const typeModel& type) {
        const std::set<std::pair<std::string, std::string>>& defined = type.getInheritedMethodSignatures();

        std::vector<std::string> signatures;
        for (const std::pair<std::string, std::string>& signature : defined)
            if (!signature.first.empty()) signatures.push_back(signature.first + signature.second);
        for (const std::pair<std::string, std::string>& signature : type.getInheritedDeclMethodSignatures())
            if (!signature.first.empty() && defined.count(signature) == 0) signatures.push_back(signature.first + signature.second);
        return signatures;
    }

    // Gets the last names of qualified names, each held as the forms of one name
    //
    std::vector<std::string> lastNamesOf(const std::vector<std::vector<std::string>>& names) {
        std::vector<std::string> last;
        for (const std::vector<std::string>& forms : names) last.push_back(forms[3]);
        return last;
    }
}

// Gets the name of a type for the reports, with the types around it and without generic arguments
//
std::string reportNameOf(const typeModel& type) {
    return type.getName().empty() ? "" : withoutGenericArguments(type.getName()[1]);
}

// Gets the facts of a type, where the method count is the count of the type stereotype rules
//
typeFacts factsOf(const typeModel& type) {
    typeFacts facts;
    if (!type.getPartFileNames().empty()) facts.fileName = type.getPartFileNames().front();
    facts.name             = reportNameOf(type);
    facts.kind             = type.getStructure();
    facts.language         = type.getUnitLanguage();
    facts.stereotypes      = type.getStereotypes();
    facts.elements         = type.getLocations();
    facts.line             = type.getLineNumber();
    facts.parents          = lastNamesOf(type.getParentNames());
    facts.inheritedParents = lastNamesOf(type.getInheritedParentNames());
    facts.unknownParent    = type.hasUnknownParent();
    facts.inheritedMethodSignatures = inheritedSignaturesOf(type);
    facts.methodCount      = static_cast<int>(countedMethods(type.getMethods()));
    facts.dataMembers      = type.dataMemberNames();
    return facts;
}

// Gets the facts of a function, given the type that holds it, if any
// A data member that a C++ constructor initializes counts as used and written, although the model counts only the uses in the body
//
functionFacts factsOf(const functionModel& function, const typeModel* type) {
    const variableUses& uses = function.getVariableUses();

    functionFacts facts;
    facts.fileName           = function.getFileName();
    facts.name               = function.getReportName();
    facts.signature          = function.getReportSignature();
    facts.language           = function.getUnitLanguage();
    facts.stereotypes        = function.getStereotypes();
    facts.element            = function.getLocation();
    facts.line               = function.getLineNumber();
    facts.endLine            = function.getEndLineNumber();
    facts.parameterList      = onOneLine(function.getParametersList());
    facts.parameterCount     = function.getParameterCount();
    facts.returnType         = function.getReportReturnType();
    facts.specifiers         = function.getReportSpecifiers();
    facts.attributes         = function.getReportAttributes();
    facts.statementCount     = function.getNonCommentStatementsCount();
    facts.objectStateUsed    = function.isFieldUsed() || !uses.dataMembersUsed.empty();
    facts.dataMembersUsed    = listOf(uses.dataMembersUsed);
    facts.dataMembersWritten = listOf(uses.dataMembersWritten);
    facts.parametersUsed     = listOf(uses.parametersUsed);
    facts.parametersWritten  = listOf(uses.parametersWritten);
    facts.globalsUsed        = listOf(uses.globalsUsed);
    facts.globalsWritten     = listOf(uses.globalsWritten);
    facts.callsToOwnType     = signaturesOf(callsOf({&function.getFunctionCalls(), &function.getInheritedCalls()}));
    facts.callsOnDataMembers = signaturesOf(callsOf({&function.getDataMemberCalls()}));
    facts.callsToOtherCode   = signaturesOf(callsToOtherCode(function));
    facts.createdObjects     = createdObjectsOf(function);
    facts.returns            = returnsOf(function);
    facts.collaboratorTypes  = collaboratorTypesOf(function, type);
    return facts;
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

}  // namespace stereocode
