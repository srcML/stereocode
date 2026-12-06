// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file element_facts.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef ELEMENT_FACTS_HPP
#define ELEMENT_FACTS_HPP

#include "archive/element_path.hpp"

#include <optional>
#include <string>
#include <vector>

namespace stereocode {

class functionModel;
class typeModel;

// The facts of a function that the detailed CSV report, the JSON report, and the library give
// A list follows the order of the code for calls and created objects, and the order of the names otherwise
//
struct functionFacts {
    std::string                     fileName;
    std::string                     name;                       // Without its type, namespaces, and generic arguments, as Count.get for a C# accessor
    std::string                     signature;                  // Name and parameter types, where _ stands for a parameter without a type
    std::string                     language;
    std::vector<std::string>        stereotypes;
    std::optional<elementLocation>  element;                    // Element in the input archive, if the function has one of its own
    int                             line{-1};                   // -1 without the positions of srcml --position
    int                             endLine{-1};
    std::string                     parameterList;              // As the code writes it
    int                             parameterCount{0};
    std::string                     returnType;                 // Empty for a constructor or a destructor
    std::vector<std::string>        specifiers;
    std::vector<std::string>        attributes;                 // Attributes or annotations
    int                             statementCount{0};
    bool                            objectStateUsed{false};     // Uses a data member, the object itself, or a method that may read inherited data members
    std::vector<std::string>        dataMembersUsed;            // Read or written
    std::vector<std::string>        dataMembersWritten;
    std::vector<std::string>        parametersUsed;
    std::vector<std::string>        parametersWritten;          // Changed for the caller
    std::vector<std::string>        globalsUsed;
    std::vector<std::string>        globalsWritten;
    std::vector<std::string>        callsToOwnType;             // Calls to the methods of its type and of the ancestors of its type
    std::vector<std::string>        callsOnDataMembers;
    std::vector<std::string>        callsToOtherCode;
    std::vector<std::string>        createdObjects;             // Classes of the objects that it creates
    std::vector<std::string>        returns;                    // Among data-member, object, created-object, parameter, and expression
    std::vector<std::string>        collaboratorTypes;          // Types of other classes that make it a collaborator
};

// The facts of a type, without its methods
//
struct typeFacts {
    std::string                     fileName;                   // File of its first part
    std::string                     name;                       // With the types around it, without generic arguments
    std::string                     kind;                       // Such as class, struct, or interface
    std::string                     language;
    std::vector<std::string>        stereotypes;
    std::vector<elementLocation>    elements;                   // Elements in the input archive, several for a C# partial type
    int                             line{-1};                   // -1 without the positions of srcml --position
    std::vector<std::string>        parents;
    std::vector<std::string>        inheritedParents;
    bool                            unknownParent{false};       // A parent is no type of the archive
    std::vector<std::string>        inheritedMethodSignatures;
    int                             methodCount{0};             // Methods that the type stereotype rules count
    std::vector<std::string>        dataMembers;
};

std::string         reportNameOf    (const typeModel&);
typeFacts           factsOf         (const typeModel&);
functionFacts       factsOf         (const functionModel&, const typeModel*);
const typeModel*    enclosingType   (const functionModel&, const std::vector<typeModel>&);

}  // namespace stereocode

#endif
