/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file stereocode.h
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * The C interface of libstereocode, which computes the stereotypes of the code elements of a srcML archive.
 *
 * A tool sets its options, analyzes an archive once, and then reads the result of that analysis in any of three forms:
 * the archive with a stereotype attribute on each labeled element, a report, or the record of each type and function.
 *
 *     stereocode_analysis* analysis = stereocode_analyze_filename("project.xml", NULL);
 *     if (!analysis) fprintf(stderr, "%s\n", stereocode_error_string());
 *     stereocode_analysis_write_archive_filename(analysis, "project.stereotypes.xml");
 *     stereocode_analysis_free(analysis);
 *
 * A function that returns a status returns STEREOCODE_STATUS_OK on success. After a failed call, stereocode_error_string()
 * gives the reason. An analysis never changes once created, so that several threads may read one analysis.
 * A later version adds a value to an enum only at its end, so that the values of this version keep their numbers.
 */

#ifndef STEREOCODE_H
#define STEREOCODE_H

#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* An archive of libsrcml, as srcml.h declares it */
struct srcml_archive;

#define STEREOCODE_STATUS_OK                0
#define STEREOCODE_STATUS_ERROR             1
#define STEREOCODE_STATUS_INVALID_ARGUMENT  2

/* The largest number of worker threads of an analysis */
#define STEREOCODE_MAX_THREADS              256

typedef struct stereocode_options  stereocode_options;
typedef struct stereocode_analysis stereocode_analysis;
typedef struct stereocode_type     stereocode_type;
typedef struct stereocode_function stereocode_function;

/* Gets the version of the library, such as 2.0.0 */
const char* stereocode_version_string(void);

/* Gets the reason of the last failed call on this thread, valid until the next call on this thread */
const char* stereocode_error_string(void);

/* Frees a buffer that a function of this library allocated */
void stereocode_memory_free(char* buffer);


/* ---- Options ---- */

/* The code elements that an analysis labels besides classes and their methods, and the form of the output archive */
enum stereocode_option {
    STEREOCODE_OPTION_FREE_FUNCTIONS = 1 << 0,  /* Free functions and static methods */
    STEREOCODE_OPTION_STRUCTS        = 1 << 1,  /* Structs (C, C++, and C#) */
    STEREOCODE_OPTION_INTERFACES     = 1 << 2,  /* Interfaces (C#, Java, and TypeScript) */
    STEREOCODE_OPTION_UNIONS         = 1 << 3,  /* Unions (C and C++) */
    STEREOCODE_OPTION_ENUMS          = 1 << 4,  /* Enums (Java) */
    STEREOCODE_OPTION_COMMENTS       = 1 << 5   /* A "// @stereotype <labels>" comment before each labeled element of the output archive */
};

/* The lists of a user that extend the lists of the library, each a file with one entry per line in sections by language */
enum stereocode_user_list {
    STEREOCODE_USER_LIST_PRIMITIVES,            /* Types that count as primitive, such as a typedef of int */
    STEREOCODE_USER_LIST_IGNORED_CALLS,         /* Calls to ignore, such as a logging function */
    STEREOCODE_USER_LIST_SPECIFIERS,            /* Specifiers to strip from types, such as an export macro */
    STEREOCODE_USER_LIST_QUERY_METHODS          /* Methods whose calls leave the object unchanged, such as size */
};

/* Receives a warning of an analysis, such as an archive without a unit in a supported language, on the thread that runs the analysis */
typedef void (*stereocode_warning_handler)(const char* message, void* context);

/* Creates the default options: classes and their methods, a computed large-class threshold, and every hardware thread up to 8 */
stereocode_options* stereocode_options_create(void);
void                stereocode_options_free(stereocode_options* options);

/* Turns one or more values of stereocode_option, joined with |, on or off */
int stereocode_options_enable(stereocode_options* options, unsigned option);
int stereocode_options_disable(stereocode_options* options, unsigned option);

/* Sets the method count above which a type can be a large-class, where 0 computes it from the analyzed types */
int stereocode_options_set_large_class_threshold(stereocode_options* options, int method_count);

/* Sets the number of worker threads from 1 to STEREOCODE_MAX_THREADS, where 0 takes every hardware thread up to 8 */
int stereocode_options_set_threads(stereocode_options* options, unsigned threads);

/* Names the file of a user list, where NULL removes the file */
int stereocode_options_set_user_list_file(stereocode_options* options, enum stereocode_user_list list, const char* filename);

/* Sets the function that receives each warning with the given context, where NULL drops the warnings */
int stereocode_options_set_warning_handler(stereocode_options* options, stereocode_warning_handler handler, void* context);


/* ---- Analysis ---- */

/*
 * Each function computes the stereotypes of one srcML input and returns the analysis, or NULL after an error.
 * NULL options stand for the default options. The options may be freed or changed once the function returns.
 * An output archive reads the input again. Thus, the file of stereocode_analyze_filename() and the buffer of
 * stereocode_analyze_memory() stay unchanged until the analysis is freed, while the other two functions keep a copy of their input.
 */

/* Reads a file, and keeps a copy of a file that gives its bytes only once, such as a named pipe */
stereocode_analysis* stereocode_analyze_filename(const char* srcml_filename, const stereocode_options* options);

stereocode_analysis* stereocode_analyze_memory(const char* buffer, size_t size, const stereocode_options* options);

/* Reads a stream in binary mode, such as standard input, to its end */
stereocode_analysis* stereocode_analyze_FILE(FILE* srcml_file, const stereocode_options* options);

/*
 * Reads the remaining units of an archive that the caller opened for reading with libsrcml, which stays open.
 * The unit numbers of the records count from the first unit that the function reads. An archive that gives no unit is an error.
 * libsrcml reports no damage of an archive, so that the analysis of a damaged archive ends at the last unit that libsrcml gives.
 */
stereocode_analysis* stereocode_analyze_archive(struct srcml_archive* archive, const stereocode_options* options);

void stereocode_analysis_free(stereocode_analysis* analysis);


/* ---- Output archive ---- */

/*
 * Each function writes every unit of the input, where each labeled element holds its stereotypes in the attribute stereotype
 * of the namespace http://www.srcML.org/srcML/stereotype.
 */

/*
 * Writes the archive under another name beside the file and replaces the file only once the archive is complete.
 * Thus, the name stands for a regular file, which also replaces a symbolic link of that name, and a stream serves a device or a pipe.
 * The file may be the input file of the analysis, while no other thread writes an archive of the analysis. The analysis then
 * writes no further archive, while its reports and its records stay.
 */
int stereocode_analysis_write_archive_filename(const stereocode_analysis* analysis, const char* srcml_filename);

/* Allocates the buffer with the archive, which ends with a null character that the size leaves out and is freed with stereocode_memory_free() */
int stereocode_analysis_write_archive_memory(const stereocode_analysis* analysis, char** buffer, size_t* size);

/* Writes to a stream in binary mode, such as standard output, which stays open */
int stereocode_analysis_write_archive_FILE(const stereocode_analysis* analysis, FILE* srcml_file);

/*
 * Appends the units to an archive that the caller opened for writing with libsrcml, which keeps its own root element and stays open.
 * An archive of one solitary unit takes only an analysis of one unit.
 */
int stereocode_analysis_write_archive(const stereocode_analysis* analysis, struct srcml_archive* archive);


/* ---- Reports ---- */

/* The reports of an analysis, where a report of free functions holds none without STEREOCODE_OPTION_FREE_FUNCTIONS */
enum stereocode_report {
    STEREOCODE_REPORT_JSON,                         /* Each labeled type with its methods and each free function, with every fact of the records */
    STEREOCODE_REPORT_CSV_TYPES,                    /* The stereotypes of each type and method */
    STEREOCODE_REPORT_CSV_FREE_FUNCTIONS,           /* The stereotypes of each free function */
    STEREOCODE_REPORT_CSV_TYPES_DETAILED,           /* The stereotypes and the facts of each type and method */
    STEREOCODE_REPORT_CSV_FREE_FUNCTIONS_DETAILED,  /* The stereotypes and the facts of each free function */
    STEREOCODE_REPORT_TEXT_TYPES,                   /* The stereotypes of each type and method in two columns */
    STEREOCODE_REPORT_TEXT_FREE_FUNCTIONS,          /* The stereotypes of each free function in two columns */
    STEREOCODE_REPORT_SETTINGS                      /* The lists in use and the large-class threshold of the analysis */
};

/* Replaces the file only once the report is complete, as stereocode_analysis_write_archive_filename() does */
int stereocode_analysis_write_report_filename(const stereocode_analysis* analysis, enum stereocode_report report, const char* filename);

/* Allocates the buffer with the report, which ends with a null character that the size leaves out and is freed with stereocode_memory_free() */
int stereocode_analysis_write_report_memory(const stereocode_analysis* analysis, enum stereocode_report report, char** buffer, size_t* size);

/* Writes to a stream, such as standard output, which stays open */
int stereocode_analysis_write_report_FILE(const stereocode_analysis* analysis, enum stereocode_report report, FILE* file);


/* ---- Records ---- */

/*
 * The records give the labeled types with their methods and, with STEREOCODE_OPTION_FREE_FUNCTIONS, the free functions,
 * in the order of the input. Each record and each text belongs to the analysis and is valid until the analysis is freed.
 * A text is NULL and a number is -1 for a fact that the input lacks, such as a line without srcml --position.
 * A record, a fact, or a position that does not exist gives NULL, -1, or the size 0. The records are built at their first use.
 * Where the memory does not suffice for them, each size is 0, and stereocode_error_string() gives the reason.
 */

size_t                     stereocode_analysis_get_type_size(const stereocode_analysis* analysis);
const stereocode_type*     stereocode_analysis_get_type(const stereocode_analysis* analysis, size_t position);
size_t                     stereocode_analysis_get_free_function_size(const stereocode_analysis* analysis);
const stereocode_function* stereocode_analysis_get_free_function(const stereocode_analysis* analysis, size_t position);

enum stereocode_type_text {
    STEREOCODE_TYPE_NAME,                           /* With the types around it, without generic arguments */
    STEREOCODE_TYPE_KIND,                           /* Such as class, struct, or interface */
    STEREOCODE_TYPE_LANGUAGE,
    STEREOCODE_TYPE_FILENAME                        /* File of its first part */
};

enum stereocode_type_number {
    STEREOCODE_TYPE_LINE,
    STEREOCODE_TYPE_METHOD_COUNT,                   /* Methods that the type stereotype rules count */
    STEREOCODE_TYPE_UNKNOWN_PARENT                  /* 1 when a parent is no type of the input, otherwise 0 */
};

enum stereocode_type_list {
    STEREOCODE_TYPE_STEREOTYPES,
    STEREOCODE_TYPE_PARENTS,
    STEREOCODE_TYPE_INHERITED_PARENTS,
    STEREOCODE_TYPE_INHERITED_METHOD_SIGNATURES,
    STEREOCODE_TYPE_DATA_MEMBERS
};

const char* stereocode_type_get_text(const stereocode_type* type, enum stereocode_type_text fact);
long        stereocode_type_get_number(const stereocode_type* type, enum stereocode_type_number fact);
size_t      stereocode_type_get_list_size(const stereocode_type* type, enum stereocode_type_list list);
const char* stereocode_type_get_list_item(const stereocode_type* type, enum stereocode_type_list list, size_t position);

/* The elements of a type in the input, several for a C# partial type: the number of the unit, from 1, and the XPath within that unit */
size_t      stereocode_type_get_element_size(const stereocode_type* type);
long        stereocode_type_get_element_unit(const stereocode_type* type, size_t position);
const char* stereocode_type_get_element_xpath(const stereocode_type* type, size_t position);

size_t                     stereocode_type_get_method_size(const stereocode_type* type);
const stereocode_function* stereocode_type_get_method(const stereocode_type* type, size_t position);

enum stereocode_function_text {
    STEREOCODE_FUNCTION_NAME,                       /* Without its type, namespaces, and generic arguments */
    STEREOCODE_FUNCTION_SIGNATURE,                  /* Name and parameter types, where _ stands for a parameter without a type */
    STEREOCODE_FUNCTION_TYPE_NAME,                  /* Type of a method, or the type whose body holds a free function */
    STEREOCODE_FUNCTION_LANGUAGE,
    STEREOCODE_FUNCTION_FILENAME,
    STEREOCODE_FUNCTION_XPATH,                      /* XPath of its element within its unit of the input */
    STEREOCODE_FUNCTION_PARAMETER_LIST,             /* As the code writes it, on one line */
    STEREOCODE_FUNCTION_RETURN_TYPE                 /* NULL for a constructor or a destructor */
};

enum stereocode_function_number {
    STEREOCODE_FUNCTION_LINE,
    STEREOCODE_FUNCTION_END_LINE,
    STEREOCODE_FUNCTION_UNIT,                       /* Number of its unit in the input, from 1 */
    STEREOCODE_FUNCTION_PARAMETER_COUNT,
    STEREOCODE_FUNCTION_STATEMENT_COUNT,
    STEREOCODE_FUNCTION_OBJECT_STATE_USED           /* 1 when it uses a data member, the object itself, or a method that may read inherited data members, otherwise 0 */
};

enum stereocode_function_list {
    STEREOCODE_FUNCTION_STEREOTYPES,
    STEREOCODE_FUNCTION_SPECIFIERS,
    STEREOCODE_FUNCTION_ATTRIBUTES,                 /* Attributes or annotations */
    STEREOCODE_FUNCTION_DATA_MEMBERS_USED,          /* Read or written */
    STEREOCODE_FUNCTION_DATA_MEMBERS_WRITTEN,
    STEREOCODE_FUNCTION_PARAMETERS_USED,
    STEREOCODE_FUNCTION_PARAMETERS_WRITTEN,         /* Changed for the caller */
    STEREOCODE_FUNCTION_GLOBALS_USED,
    STEREOCODE_FUNCTION_GLOBALS_WRITTEN,
    STEREOCODE_FUNCTION_CALLS_TO_OWN_TYPE,          /* Calls to the methods of its type and of the ancestors of its type */
    STEREOCODE_FUNCTION_CALLS_ON_DATA_MEMBERS,
    STEREOCODE_FUNCTION_CALLS_TO_OTHER_CODE,
    STEREOCODE_FUNCTION_CREATED_OBJECTS,            /* Classes of the objects that it creates */
    STEREOCODE_FUNCTION_RETURNS,                    /* Among data-member, object, created-object, parameter, and expression */
    STEREOCODE_FUNCTION_COLLABORATOR_TYPES          /* Types of other classes that make it a collaborator */
};

const char* stereocode_function_get_text(const stereocode_function* function, enum stereocode_function_text fact);
long        stereocode_function_get_number(const stereocode_function* function, enum stereocode_function_number fact);
size_t      stereocode_function_get_list_size(const stereocode_function* function, enum stereocode_function_list list);
const char* stereocode_function_get_list_item(const stereocode_function* function, enum stereocode_function_list list, size_t position);

#ifdef __cplusplus
}
#endif

#endif
