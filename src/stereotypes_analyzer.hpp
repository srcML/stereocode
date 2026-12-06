// SPDX-License-Identifier: GPL-3.0-only
/**
 * @file stereotypes_analyzer.hpp
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 */

#ifndef STEREOTYPES_ANALYZER_HPP
#define STEREOTYPES_ANALYZER_HPP

#include "options.hpp"
#include "archive/input_archive.hpp"
#include "model/global_variables.hpp"
#include "output/text_sink.hpp"
#include "rules/language_tables.hpp"
#include "rules/stereotype_rules.hpp"
#include "model/type_index.hpp"
#include "model/unit_models.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct srcml_archive;

namespace stereocode {

class outputArchive;

// The reports of an analysis
enum class reportKind { json, typeCsv, freeFunctionCsv, detailedTypeCsv, detailedFreeFunctionCsv, typeTxt, freeFunctionTxt, settings };

// Computes the stereotypes of one srcML input and then writes the output archive and the reports of that analysis
//
class stereotypesAnalyzer {
public:
    explicit             stereotypesAnalyzer            (const options&);
    // The models keep pointers to the tables of the analyzer, so the analyzer is never copied
                         stereotypesAnalyzer            (const stereotypesAnalyzer&) = delete;
    stereotypesAnalyzer& operator=                      (const stereotypesAnalyzer&) = delete;

    void                 analyze                        (srcmlInput);
    void                 writeArchive                   (outputArchive&) const;
    void                 writeReport                    (reportKind, const textSink&) const;

    std::vector<const typeModel*>       reportedTypes       () const;
    std::vector<const functionModel*>   reportedFunctions   () const;
    const std::vector<typeModel>&       everyType           () const    { return types; }
    const srcmlInput&                   input               () const    { return *source; }
    int                                 units               () const    { return unitCount; }
private:
    // Progress of a type in the walk that collects inherited data members
    enum class inheritance { pending, onPath, done };

    options                                             settings;           // Settings of the analysis
    std::optional<srcmlInput>                           source;             // Input of the analysis, which each output archive reads again
    std::string                                         thresholdDescription; // Large-class threshold of the analysis, for the settings report
    int                                                 unitCount{0};       // Units of the input, in any language
    languageTables                                      tables;             // XPaths and lists that the models read
    std::vector<typeModel>                              types;              // Types in the order of the units, each C# partial type merged into its first part
    std::vector<std::optional<std::size_t>>             enclosingTypes;     // For each type, the earlier type whose object encloses an object of a Java inner class
    std::unordered_map<std::string, std::size_t>        partialTypes;       // Positions of the C# partial types by namespace and name
    typeIndex                                           typeNames;          // Names of the types, for parents and methods defined outside their types, and the aliases of types
    std::vector<functionModel>                          freeFunctions;      // List of free functions
    std::vector<std::vector<std::string>>               freeFunctionScopes; // Namespaces around each free function, until analyzeFreeFunctions()
    std::vector<std::vector<usingDirective>>            freeFunctionDirectives; // Using directives for each free function whose C++ name has a qualifier, until analyzeFreeFunctions()
    globalVariables                                     globals;            // Globals of every unit, since a unit may use a global of another unit
    std::unordered_set<std::string>                     globalStaticImports; // Types of the C# static imports that hold for every unit
    staticOverloads                                     staticMethods;      // Numbers of arguments of the static methods of the types
    extensionMethods                                    extensions;         // C# extension methods by the language and the name of the method
    std::unordered_set<std::string>                     valueTypes;         // Names of the C# structs and enums, whose values a parameter copies
    std::unordered_set<std::string>                     cClassNames;        // Classes that the C markup of C++ headers hides
    std::unordered_set<std::string>                     declaredTypeNames;  // Names of the C++ types and aliases of every unit, whatever the options
    std::vector<functionModel>                          cClassMethods;      // Definitions of the methods of these classes, which are unclassified
    std::unordered_map<std::string, callableNames>      archiveNames;       // Classes of each language, and the free functions of each language in which a call of a class creates an object

    int                  findModels                     (srcml_archive*);
    void                 mergeModels                    (unitModels);
    void                 indexTypes                     ();
    void                 confirmReturnTypeMacros        ();
    void                 declareMethodMembers           ();
    void                 findCreatedObjects             ();
    void                 findInheritedDataMembers       (std::size_t, std::vector<inheritance>&, std::vector<std::vector<std::size_t>>&);
    std::optional<std::size_t> findParentType           (std::size_t, std::size_t) const;
    std::optional<std::size_t> findDefinitionType       (const functionModel&, const std::vector<std::string>&, const std::vector<usingDirective>&) const;
    bool                 declaresStaticMethod           (std::size_t, const std::string&, const functionModel&) const;
    std::string          spelledTypes                   (std::vector<writtenType>, const typeModel&, const elementLocation&, const std::string&) const;
    std::vector<std::size_t>   findWrittenTypes         (std::size_t, const std::string&, int, bool) const;
    bool                 isCClassMethod                 (const functionModel&) const;
    bool                 isLabeled                      (const typeModel&) const;

    void                 analyzeFreeFunctions           ();
    void                 addGlobalStaticImports         ();
    void                 addAncestorStaticHolders       ();
    void                 findHolderFunctions            ();

};

}  // namespace stereocode

#endif
