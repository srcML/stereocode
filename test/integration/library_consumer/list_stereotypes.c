/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file list_stereotypes.c
 *
 * @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
 *
 * This file is part of the Stereocode application.
 *
 * Prints the stereotypes and the element of each type, method, and free function of a srcML archive,
 * and writes the archive with its stereotypes to a second file
 */

#include <stereocode.h>

#include <stdio.h>

static void print_function(const char* indent, const stereocode_function* function) {
    size_t position;

    printf("%s%s:", indent, stereocode_function_get_text(function, STEREOCODE_FUNCTION_NAME));
    for (position = 0; position < stereocode_function_get_list_size(function, STEREOCODE_FUNCTION_STEREOTYPES); ++position)
        printf(" %s", stereocode_function_get_list_item(function, STEREOCODE_FUNCTION_STEREOTYPES, position));
    printf(" (unit %ld, %s)\n", stereocode_function_get_number(function, STEREOCODE_FUNCTION_UNIT),
           stereocode_function_get_text(function, STEREOCODE_FUNCTION_XPATH));
}

static void print_type(const stereocode_type* type) {
    size_t position;

    printf("%s:", stereocode_type_get_text(type, STEREOCODE_TYPE_NAME));
    for (position = 0; position < stereocode_type_get_list_size(type, STEREOCODE_TYPE_STEREOTYPES); ++position)
        printf(" %s", stereocode_type_get_list_item(type, STEREOCODE_TYPE_STEREOTYPES, position));
    printf(" (unit %ld, %s)\n", stereocode_type_get_element_unit(type, 0), stereocode_type_get_element_xpath(type, 0));

    for (position = 0; position < stereocode_type_get_method_size(type); ++position)
        print_function("  ", stereocode_type_get_method(type, position));
}

int main(int argc, char* argv[]) {
    stereocode_options* options;
    stereocode_analysis* analysis;
    size_t position;
    int status;

    if (argc != 3) {
        fprintf(stderr, "Usage: list_stereotypes <srcML archive> <output archive>\n");
        return 2;
    }

    options = stereocode_options_create();
    if (!options || stereocode_options_enable(options, STEREOCODE_OPTION_FREE_FUNCTIONS) != STEREOCODE_STATUS_OK) {
        fprintf(stderr, "Error: %s\n", stereocode_error_string());
        return 1;
    }
    analysis = stereocode_analyze_filename(argv[1], options);
    stereocode_options_free(options);
    if (!analysis) {
        fprintf(stderr, "Error: %s\n", stereocode_error_string());
        return 1;
    }

    for (position = 0; position < stereocode_analysis_get_type_size(analysis); ++position)
        print_type(stereocode_analysis_get_type(analysis, position));
    for (position = 0; position < stereocode_analysis_get_free_function_size(analysis); ++position)
        print_function("", stereocode_analysis_get_free_function(analysis, position));

    status = stereocode_analysis_write_archive_filename(analysis, argv[2]);
    if (status != STEREOCODE_STATUS_OK) fprintf(stderr, "Error: %s\n", stereocode_error_string());
    stereocode_analysis_free(analysis);
    return status == STEREOCODE_STATUS_OK ? 0 : 1;
}
