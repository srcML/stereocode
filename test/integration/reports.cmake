# SPDX-License-Identifier: GPL-3.0-only
# @file reports.cmake
#
# @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
#
# This file is part of the Stereocode application.
#
# Integration checks of the CSV and text reports
# test/CMakeLists.txt registers each function check_<name> as the test integration/reports/<name>

include(${CMAKE_CURRENT_LIST_DIR}/run_and_check.cmake)

# The CSV reports of types and of free functions (-f -r)
# A STEREOCODE_SANITIZE build also detects undefined behavior while the reports are written
function(check_free_function_csv)
    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")

    run_stereocode(input.xml -f -r)
    expect_exit(0)
    expect_file_content("${WORK_DIR}/input.stereotypes.xml" "${SAMPLE_OUTPUT}")
    expect_file_content("${WORK_DIR}/input.stereotypes.csv" "${SAMPLE_CSV}")
    expect_file_content("${WORK_DIR}/input.free_functions.stereotypes.csv" "${SAMPLE_FREE_FUNCTIONS_CSV}")
endfunction()

# With -d, the run writes the CSV reports and no srcML output archive
# A STEREOCODE_SANITIZE build also detects memory that the run never frees
function(check_csv_without_srcml_output)
    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")

    run_stereocode(input.xml -d -r)
    expect_exit(0)
    expect_file_content("${WORK_DIR}/input.stereotypes.csv" "${SAMPLE_CSV}")
    expect_missing("${WORK_DIR}/input.free_functions.stereotypes.csv")
    expect_missing("${WORK_DIR}/input.stereotypes.xml")
    expect_no_temporary_file("${WORK_DIR}")
endfunction()

# The CSV reports take the name of the srcML output archive and sit beside it, with or without -d
# A report that cannot be created stops the run with an error that names the report, and the run writes no output
# A report that cannot replace its file stops the run before the archive replaces its file, which may be the input
function(check_csv_beside_output)
    file(MAKE_DIRECTORY "${WORK_DIR}/input" "${WORK_DIR}/results")
    file(WRITE "${WORK_DIR}/input/sample.xml" "${SAMPLE_INPUT}")

    run_stereocode(input/sample.xml -f -r -o results/sample.out.xml)
    expect_exit(0)
    expect_file_content("${WORK_DIR}/results/sample.out.xml" "${SAMPLE_OUTPUT}")
    expect_file_content("${WORK_DIR}/results/sample.out.stereotypes.csv" "${SAMPLE_CSV}")
    expect_file_content("${WORK_DIR}/results/sample.out.free_functions.stereotypes.csv" "${SAMPLE_FREE_FUNCTIONS_CSV}")
    expect_missing("${WORK_DIR}/input/sample.stereotypes.csv")
    expect_missing("${WORK_DIR}/input/sample.free_functions.stereotypes.csv")

    run_stereocode(input/sample.xml -d -r -o results/only_reports.xml)
    expect_exit(0)
    expect_file_content("${WORK_DIR}/results/only_reports.stereotypes.csv" "${SAMPLE_CSV}")
    expect_missing("${WORK_DIR}/results/only_reports.xml")

    run_stereocode(input/sample.xml -d -r -o missing/sample.xml)
    expect_error()
    if(NOT "${RUN_ERROR}" MATCHES "missing/sample.stereotypes.csv")
        message(FATAL_ERROR "The error does not name the CSV report: ${RUN_ERROR}")
    endif()
    expect_missing("${WORK_DIR}/missing")

    # An output that cannot be created, as a JSON report in a missing folder, stops the run, which removes the outputs created before it
    run_stereocode(input/sample.xml -f -r -o results/blocked.xml -n missing/blocked.json)
    expect_error()
    if(NOT "${RUN_ERROR}" MATCHES "missing/blocked.json")
        message(FATAL_ERROR "The error does not name the JSON report: ${RUN_ERROR}")
    endif()
    foreach(output blocked.xml blocked.stereotypes.csv blocked.free_functions.stereotypes.csv)
        expect_missing("${WORK_DIR}/results/${output}")
    endforeach()
    expect_no_temporary_file("${WORK_DIR}/results")

    # A folder in place of a report keeps the report from replacing it, so the archive stays a temporary file
    file(MAKE_DIRECTORY "${WORK_DIR}/results/moved.stereotypes.csv")
    run_stereocode(input/sample.xml -r -o results/moved.xml)
    expect_error()
    if(NOT "${RUN_ERROR}" MATCHES "results/moved.stereotypes.csv")
        message(FATAL_ERROR "The error does not name the CSV report: ${RUN_ERROR}")
    endif()
    expect_missing("${WORK_DIR}/results/moved.xml")
    expect_no_temporary_file("${WORK_DIR}/results")

    # With -o naming the input archive, such a failure keeps the input
    file(WRITE "${WORK_DIR}/results/inplace.xml" "${SAMPLE_INPUT}")
    file(MAKE_DIRECTORY "${WORK_DIR}/results/inplace.stereotypes.csv")
    run_stereocode(results/inplace.xml -r -o results/inplace.xml)
    expect_error()
    expect_file_content("${WORK_DIR}/results/inplace.xml" "${SAMPLE_INPUT}")
    expect_no_temporary_file("${WORK_DIR}/results")
endfunction()

# The CSV reports hold a row for a type without methods, and the verbose report has a column for the stereotypes of the type
# The rows follow the order of the types in the input archive
#
# The C++ file:
#   class E {                          class A {
#       int x;                             int y;
#   };                                 public:
#                                          int getY() const { return y; }
#                                      };
function(check_csv_type_rows)
    set(INPUT [=[
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<unit xmlns="http://www.srcML.org/srcML/src" revision="1.0.0" language="C++" filename="e.cpp"><class>class <name>E</name> <block>{<private type="default">
    <decl_stmt><decl><type><name>int</name></type> <name>x</name></decl>;</decl_stmt>
</private>}</block>;</class>

<class>class <name>A</name> <block>{<private type="default">
    <decl_stmt><decl><type><name>int</name></type> <name>y</name></decl>;</decl_stmt>
</private><public>public:
    <function><type><name>int</name></type> <name>getY</name><parameter_list>()</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>y</name></expr>;</return> </block_content>}</block></function>
</public>}</block>;</class>
</unit>
]=])

    set(EXPECTED_CSV [=[
type_name,type_stereotype,function_name,function_stereotype
"E","empty","N/A","N/A"
"A","data-provider data-class small-class","getY","get"
]=])

    set(VERBOSE_HEADER "type_file_name,type_name,type_stereotype,type_parents,type_inherited_parents,type_unknown_parents,type_inherited_function_signatures,function_file_name,function_name,function_stereotype,function_line_number,function_signature,function_unit_language,function_parameters_list,function_return_type,function_specifiers,function_external_calls,function_internal_calls,function_attributes,function_field_used,function_fields_modified,function_calls_on_fields,type_kind,type_line_number,type_method_count,type_data_members,function_end_line_number,function_statement_count,function_parameter_count,function_data_members_used,function_data_members_written,function_calls_on_data_members,function_parameters_used,function_parameters_written,function_globals_used,function_globals_written,function_created_objects,function_returns,function_collaborator_types")
    set(VERBOSE_EMPTY_TYPE_ROW [=["e.cpp","E","empty","N/A","N/A","False","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","class","N/A","0","x","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A","N/A"]=])

    file(WRITE "${WORK_DIR}/input.xml" "${INPUT}")

    run_stereocode(input.xml -d -r)
    expect_exit(0)
    expect_file_content("${WORK_DIR}/input.stereotypes.csv" "${EXPECTED_CSV}")

    run_stereocode(input.xml -d -b)
    expect_exit(0)
    file(STRINGS "${WORK_DIR}/input.stereotypes.csv" verboseRows)
    list(LENGTH verboseRows rowCount)
    if(NOT rowCount EQUAL 3)
        message(FATAL_ERROR "Expected a header and two rows in the verbose report, got ${rowCount} lines")
    endif()
    list(GET verboseRows 0 header)
    list(GET verboseRows 1 emptyTypeRow)
    list(GET verboseRows 2 typeRow)
    if(NOT header STREQUAL VERBOSE_HEADER)
        message(FATAL_ERROR "Unexpected header of the verbose report:\n${header}")
    endif()
    if(NOT emptyTypeRow STREQUAL VERBOSE_EMPTY_TYPE_ROW)
        message(FATAL_ERROR "Unexpected row of the type without methods:\n${emptyTypeRow}")
    endif()
    if(NOT typeRow MATCHES "^\"e.cpp\",\"A\",\"data-provider data-class small-class\",\"N/A\",\"N/A\",\"False\",\"N/A\",\"e.cpp\",\"getY\",\"get\",")
        message(FATAL_ERROR "Unexpected row of the method getY:\n${typeRow}")
    endif()
endfunction()

# Fails unless a row of the report starts with columns that match the regular expression, given in one or more parts
function(expect_row report)
    string(CONCAT rowStart ${ARGN})
    file(READ "${WORK_DIR}/${report}" content)
    if(NOT content MATCHES "\n${rowStart}")
        message(FATAL_ERROR "No row of ${report} starts with\n${rowStart}\n${content}")
    endif()
endfunction()

# The verbose CSV reports (-b) give the file of the type and the file of the function, list each inherited parent once,
# flag a parent that has the simple name of its child as unknown, list the specifiers of a function in source order,
# give each signature with the types of its parameters, without their names and specifiers, and name a nested type with the types around it
#
# The archive holds these files:
#   chain.hpp   class Base { protected: int a; };
#               class Mid : public Base { };
#               class Leaf : public Mid { public: int twice() const { return a * 2; } };
#               class Tip : public Leaf { public: int getA() const { return a; } };
#   self.hpp    class Widget : public ui::Widget { int w; public: int width() const { return w; } };
#   Self.cs     public class Logger : Framework.Logger { private int level; public int Level() { return level; } }
#   Spec.cs     class A { int x; protected internal virtual unsafe int GetX() { return x; } }
#   split.hpp   class Counter { int count; public: int get() const { return count; } void add(int n); };
#   split.cpp   void Counter::add(int n) { count += n; }
#               int twice(int v) { return 2 * v; }
#   overloads.hpp class Meter { int m_v; public: int scale(int unit, int count) const { return m_v * unit * count; }
#                               double scale(double unit, double count) const { return m_v * unit * count; }
#                               void reset(const Meter& other, unsigned long n = 2); };
#               class Probe : public Meter { };
#   nested.hpp  class Outer { public: class Inner { int v; public: int get() const { return v; } }; };
#   Nested.cs   class Box<T> { class Slot { int n; public int Get() { return n; } } }
function(check_verbose_csv)
    set(INPUT [=[
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<unit xmlns="http://www.srcML.org/srcML/src" revision="1.0.0">

<unit revision="1.0.0" language="C++" filename="chain.hpp"><class>class <name>Base</name> <block>{<private type="default"> </private><protected>protected: <decl_stmt><decl><type><name>int</name></type> <name>a</name></decl>;</decl_stmt> </protected>}</block>;</class>
<class>class <name>Mid</name> <super_list>: <super><specifier>public</specifier> <name>Base</name></super></super_list> <block>{<private type="default"> </private>}</block>;</class>
<class>class <name>Leaf</name> <super_list>: <super><specifier>public</specifier> <name>Mid</name></super></super_list> <block>{<private type="default"> </private><public>public: <function><type><name>int</name></type> <name>twice</name><parameter_list>()</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>a</name> <operator>*</operator> <literal type="number">2</literal></expr>;</return> </block_content>}</block></function> </public>}</block>;</class>
<class>class <name>Tip</name> <super_list>: <super><specifier>public</specifier> <name>Leaf</name></super></super_list> <block>{<private type="default"> </private><public>public: <function><type><name>int</name></type> <name>getA</name><parameter_list>()</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>a</name></expr>;</return> </block_content>}</block></function> </public>}</block>;</class>
</unit>

<unit revision="1.0.0" language="C++" filename="self.hpp"><class>class <name>Widget</name> <super_list>: <super><specifier>public</specifier> <name><name>ui</name><operator>::</operator><name>Widget</name></name></super></super_list> <block>{<private type="default">
    <decl_stmt><decl><type><name>int</name></type> <name>w</name></decl>;</decl_stmt>
</private><public>public:
    <function><type><name>int</name></type> <name>width</name><parameter_list>()</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>w</name></expr>;</return> </block_content>}</block></function>
</public>}</block>;</class>
</unit>

<unit revision="1.0.0" language="C#" filename="Self.cs"><class><specifier>public</specifier> class <name>Logger</name> <super_list>: <super><name><name>Framework</name><operator>.</operator><name>Logger</name></name></super></super_list> <block>{
    <decl_stmt><decl><type><specifier>private</specifier> <name>int</name></type> <name>level</name></decl>;</decl_stmt>
    <function><type><specifier>public</specifier> <name>int</name></type> <name>Level</name><parameter_list>()</parameter_list> <block>{<block_content> <return>return <expr><name>level</name></expr>;</return> </block_content>}</block></function>
}</block></class>
</unit>

<unit revision="1.0.0" language="C#" filename="Spec.cs"><class>class <name>A</name> <block>{
    <decl_stmt><decl><type><name>int</name></type> <name>x</name></decl>;</decl_stmt>
    <function><type><specifier>protected</specifier> <specifier>internal</specifier> <specifier>virtual</specifier> <specifier>unsafe</specifier> <name>int</name></type> <name>GetX</name><parameter_list>()</parameter_list> <block>{<block_content> <return>return <expr><name>x</name></expr>;</return> </block_content>}</block></function>
}</block></class>
</unit>

<unit revision="1.0.0" language="C++" filename="split.hpp"><class>class <name>Counter</name> <block>{<private type="default">
    <decl_stmt><decl><type><name>int</name></type> <name>count</name></decl>;</decl_stmt>
</private><public>public:
    <function><type><name>int</name></type> <name>get</name><parameter_list>()</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>count</name></expr>;</return> </block_content>}</block></function>
    <function_decl><type><name>void</name></type> <name>add</name><parameter_list>(<parameter><decl><type><name>int</name></type> <name>n</name></decl></parameter>)</parameter_list>;</function_decl>
</public>}</block>;</class>
</unit>

<unit revision="1.0.0" language="C++" filename="split.cpp"><function><type><name>void</name></type> <name><name>Counter</name><operator>::</operator><name>add</name></name><parameter_list>(<parameter><decl><type><name>int</name></type> <name>n</name></decl></parameter>)</parameter_list> <block>{<block_content> <expr_stmt><expr><name>count</name> <operator>+=</operator> <name>n</name></expr>;</expr_stmt> </block_content>}</block></function>

<function><type><name>int</name></type> <name>twice</name><parameter_list>(<parameter><decl><type><name>int</name></type> <name>v</name></decl></parameter>)</parameter_list> <block>{<block_content> <return>return <expr><literal type="number">2</literal> <operator>*</operator> <name>v</name></expr>;</return> </block_content>}</block></function>
</unit>

<unit revision="1.0.0" language="C++" filename="overloads.hpp"><class>class <name>Meter</name> <block>{<private type="default"> <decl_stmt><decl><type><name>int</name></type> <name>m_v</name></decl>;</decl_stmt> </private><public>public: <function><type><name>int</name></type> <name>scale</name><parameter_list>(<parameter><decl><type><name>int</name></type> <name>unit</name></decl></parameter>, <parameter><decl><type><name>int</name></type> <name>count</name></decl></parameter>)</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>m_v</name> <operator>*</operator> <name>unit</name> <operator>*</operator> <name>count</name></expr>;</return> </block_content>}</block></function> <function><type><name>double</name></type> <name>scale</name><parameter_list>(<parameter><decl><type><name>double</name></type> <name>unit</name></decl></parameter>, <parameter><decl><type><name>double</name></type> <name>count</name></decl></parameter>)</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>m_v</name> <operator>*</operator> <name>unit</name> <operator>*</operator> <name>count</name></expr>;</return> </block_content>}</block></function> <function_decl><type><name>void</name></type> <name>reset</name><parameter_list>(<parameter><decl><type><specifier>const</specifier> <name>Meter</name><modifier>&amp;</modifier></type> <name>other</name></decl></parameter>, <parameter><decl><type><name>unsigned</name> <name>long</name></type> <name>n</name> <init>= <expr><literal type="number">2</literal></expr></init></decl></parameter>)</parameter_list>;</function_decl> </public>}</block>;</class>
<class>class <name>Probe</name> <super_list>: <super><specifier>public</specifier> <name>Meter</name></super></super_list> <block>{<private type="default"> </private>}</block>;</class>
</unit>

<unit revision="1.0.0" language="C++" filename="nested.hpp"><class>class <name>Outer</name> <block>{<private type="default"> </private><public>public: <class>class <name>Inner</name> <block>{<private type="default"> <decl_stmt><decl><type><name>int</name></type> <name>v</name></decl>;</decl_stmt> </private><public>public: <function><type><name>int</name></type> <name>get</name><parameter_list>()</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>v</name></expr>;</return> </block_content>}</block></function> </public>}</block>;</class> </public>}</block>;</class>
</unit>

<unit revision="1.0.0" language="C#" filename="Nested.cs"><class>class <name><name>Box</name><argument_list type="generic">&lt;<argument><name>T</name></argument>&gt;</argument_list></name> <block>{ <class>class <name>Slot</name> <block>{ <decl_stmt><decl><type><name>int</name></type> <name>n</name></decl>;</decl_stmt> <function><type><specifier>public</specifier> <name>int</name></type> <name>Get</name><parameter_list>()</parameter_list> <block>{<block_content> <return>return <expr><name>n</name></expr>;</return> </block_content>}</block></function> }</block></class> }</block></class>
</unit>

</unit>
]=])

    file(WRITE "${WORK_DIR}/input.xml" "${INPUT}")

    run_stereocode(input.xml -f -d -b)
    expect_exit(0)

    # The type columns: file, name, stereotypes, parents, inherited parents, unknown parents
    expect_row(input.stereotypes.csv [=["chain.hpp","Base","[^"]*","N/A","N/A","False",]=])
    expect_row(input.stereotypes.csv [=["chain.hpp","Mid","[^"]*","Base","N/A","False",]=])
    expect_row(input.stereotypes.csv [=["chain.hpp","Leaf","[^"]*","Mid","Base","False",]=])
    expect_row(input.stereotypes.csv [=["chain.hpp","Tip","[^"]*","Leaf","Mid Base","False",]=])
    expect_row(input.stereotypes.csv [=["self.hpp","Widget","[^"]*","Widget","N/A","True",]=])
    expect_row(input.stereotypes.csv [=["Self.cs","Logger","[^"]*","Logger","N/A","True",]=])

    # The function columns of an out-of-class method and of a free function start with the file of the function
    expect_row(input.stereotypes.csv [=["split.hpp","Counter","[^"]*","N/A","N/A","False","N/A","split.cpp","add",]=])
    expect_row(input.free_functions.stereotypes.csv [=["N/A","N/A","N/A","N/A","N/A","N/A","N/A","split.cpp","twice",]=])

    # A nested type takes the names of the types around it, as in the report without -b, and the generic arguments of every name stay out
    expect_row(input.stereotypes.csv [=["nested.hpp","Outer::Inner","[^"]*","N/A","N/A","False","N/A","nested.hpp","get",]=])
    expect_row(input.stereotypes.csv [=["Nested.cs","Box.Slot","[^"]*","N/A","N/A","False","N/A","Nested.cs","Get",]=])

    # A signature holds the types of the parameters, which tell overloads of one name and count apart
    expect_row(input.stereotypes.csv [=["overloads.hpp","Meter","[^"]*","N/A","N/A","False","N/A","overloads.hpp","scale","[^"]*","N/A","scale\(int,int\)",]=])
    expect_row(input.stereotypes.csv [=["overloads.hpp","Meter","[^"]*","N/A","N/A","False","N/A","overloads.hpp","scale","[^"]*","N/A","scale\(double,double\)",]=])
    expect_row(input.stereotypes.csv [=["overloads.hpp","Probe","[^"]*","Meter","N/A","False","scale\(double,double\) scale\(int,int\) reset\(Meter&,unsignedlong\)",]=])

    file(READ "${WORK_DIR}/input.stereotypes.csv" report)
    if(NOT report MATCHES "\n\"Spec.cs\",\"A\",[^\n]*,\"GetX\",[^\n]*,\"protected internal virtual unsafe\",")
        message(FATAL_ERROR "The specifiers of GetX are not in source order:\n${report}")
    endif()

    # The types follow the order of the input archive
    string(REGEX MATCHALL "\n\"[^\"]*\",\"[^\"]*\"" typeColumns "${report}")
    list(REMOVE_DUPLICATES typeColumns)
    string(REPLACE "\n" "" typeColumns "${typeColumns}")
    set(expectedTypes [=["chain.hpp","Base"]=] [=["chain.hpp","Mid"]=] [=["chain.hpp","Leaf"]=] [=["chain.hpp","Tip"]=]
                      [=["self.hpp","Widget"]=] [=["Self.cs","Logger"]=] [=["Spec.cs","A"]=] [=["split.hpp","Counter"]=]
                      [=["overloads.hpp","Meter"]=] [=["overloads.hpp","Probe"]=] [=["nested.hpp","Outer"]=] [=["nested.hpp","Outer::Inner"]=]
                      [=["Nested.cs","Box"]=] [=["Nested.cs","Box.Slot"]=])
    if(NOT typeColumns STREQUAL expectedTypes)
        message(FATAL_ERROR "The types do not follow the order of the input archive:\n${typeColumns}")
    endif()
endfunction()

# The verbose CSV report gives the line of each function in an archive that srcml --position writes, the calls of a method to the
# other methods of its type apart from its other calls, the return type without the specifiers of the declaration, the attributes of C#
# and the annotations of Java, with each quote doubled, and the class of a static method
#
# Report.cs                                          Clock.java
#   public class Report                                public class Clock {
#   {                                                      private int ticks;
#       private int total;
#                                                          @Deprecated
#       [System.Obsolete("Use Sum")]                       public int ticks() { return ticks; }
#       public int Total() { return total; }           }
#
#       public int Twice() { return Double(Total()); }
#
#       private static int Double(int value) { return 2 * value; }
#   }
function(check_verbose_csv_details)
    set(INPUT [=[
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<unit xmlns="http://www.srcML.org/srcML/src" xmlns:pos="http://www.srcML.org/srcML/position" revision="1.0.0" pos:tabs="8">

<unit revision="1.0.0" language="C#" filename="Report.cs" pos:tabs="8"><class pos:start="1:1" pos:end="11:1"><specifier pos:start="1:1" pos:end="1:6">public</specifier> class <name pos:start="1:14" pos:end="1:19">Report</name>
<block pos:start="2:1" pos:end="11:1">{
    <decl_stmt pos:start="3:5" pos:end="3:22"><decl pos:start="3:5" pos:end="3:21"><type pos:start="3:5" pos:end="3:15"><specifier pos:start="3:5" pos:end="3:11">private</specifier> <name pos:start="3:13" pos:end="3:15">int</name></type> <name pos:start="3:17" pos:end="3:21">total</name></decl>;</decl_stmt>

    <function pos:start="5:5" pos:end="6:40"><attribute pos:start="5:5" pos:end="5:32">[<expr pos:start="5:6" pos:end="5:31"><call pos:start="5:6" pos:end="5:31"><name pos:start="5:6" pos:end="5:20"><name pos:start="5:6" pos:end="5:11">System</name><operator pos:start="5:12" pos:end="5:12">.</operator><name pos:start="5:13" pos:end="5:20">Obsolete</name></name><argument_list pos:start="5:21" pos:end="5:31">(<argument pos:start="5:22" pos:end="5:30"><expr pos:start="5:22" pos:end="5:30"><literal type="string" pos:start="5:22" pos:end="5:30">"Use Sum"</literal></expr></argument>)</argument_list></call></expr>]</attribute>
    <type pos:start="6:5" pos:end="6:14"><specifier pos:start="6:5" pos:end="6:10">public</specifier> <name pos:start="6:12" pos:end="6:14">int</name></type> <name pos:start="6:16" pos:end="6:20">Total</name><parameter_list pos:start="6:21" pos:end="6:22">()</parameter_list> <block pos:start="6:24" pos:end="6:40">{<block_content pos:start="6:25" pos:end="6:39"> <return pos:start="6:26" pos:end="6:38">return <expr pos:start="6:33" pos:end="6:37"><name pos:start="6:33" pos:end="6:37">total</name></expr>;</return> </block_content>}</block></function>

    <function pos:start="8:5" pos:end="8:50"><type pos:start="8:5" pos:end="8:14"><specifier pos:start="8:5" pos:end="8:10">public</specifier> <name pos:start="8:12" pos:end="8:14">int</name></type> <name pos:start="8:16" pos:end="8:20">Twice</name><parameter_list pos:start="8:21" pos:end="8:22">()</parameter_list> <block pos:start="8:24" pos:end="8:50">{<block_content pos:start="8:25" pos:end="8:49"> <return pos:start="8:26" pos:end="8:48">return <expr pos:start="8:33" pos:end="8:47"><call pos:start="8:33" pos:end="8:47"><name pos:start="8:33" pos:end="8:38">Double</name><argument_list pos:start="8:39" pos:end="8:47">(<argument pos:start="8:40" pos:end="8:46"><expr pos:start="8:40" pos:end="8:46"><call pos:start="8:40" pos:end="8:46"><name pos:start="8:40" pos:end="8:44">Total</name><argument_list pos:start="8:45" pos:end="8:46">()</argument_list></call></expr></argument>)</argument_list></call></expr>;</return> </block_content>}</block></function>

    <function pos:start="10:5" pos:end="10:62"><type pos:start="10:5" pos:end="10:22"><specifier pos:start="10:5" pos:end="10:11">private</specifier> <specifier pos:start="10:13" pos:end="10:18">static</specifier> <name pos:start="10:20" pos:end="10:22">int</name></type> <name pos:start="10:24" pos:end="10:29">Double</name><parameter_list pos:start="10:30" pos:end="10:40">(<parameter pos:start="10:31" pos:end="10:39"><decl pos:start="10:31" pos:end="10:39"><type pos:start="10:31" pos:end="10:33"><name pos:start="10:31" pos:end="10:33">int</name></type> <name pos:start="10:35" pos:end="10:39">value</name></decl></parameter>)</parameter_list> <block pos:start="10:42" pos:end="10:62">{<block_content pos:start="10:43" pos:end="10:61"> <return pos:start="10:44" pos:end="10:60">return <expr pos:start="10:51" pos:end="10:59"><literal type="number" pos:start="10:51" pos:end="10:51">2</literal> <operator pos:start="10:53" pos:end="10:53">*</operator> <name pos:start="10:55" pos:end="10:59">value</name></expr>;</return> </block_content>}</block></function>
}</block></class>
</unit>

<unit revision="1.0.0" language="Java" filename="Clock.java" pos:tabs="8"><class pos:start="1:1" pos:end="6:1"><specifier pos:start="1:1" pos:end="1:6">public</specifier> class <name pos:start="1:14" pos:end="1:18">Clock</name> <block pos:start="1:20" pos:end="6:1">{
    <decl_stmt pos:start="2:5" pos:end="2:22"><decl pos:start="2:5" pos:end="2:21"><type pos:start="2:5" pos:end="2:15"><specifier pos:start="2:5" pos:end="2:11">private</specifier> <name pos:start="2:13" pos:end="2:15">int</name></type> <name pos:start="2:17" pos:end="2:21">ticks</name></decl>;</decl_stmt>

    <function pos:start="4:5" pos:end="5:40"><annotation pos:start="4:5" pos:end="4:15">@<name pos:start="4:6" pos:end="4:15">Deprecated</name></annotation>
    <type pos:start="5:5" pos:end="5:14"><specifier pos:start="5:5" pos:end="5:10">public</specifier> <name pos:start="5:12" pos:end="5:14">int</name></type> <name pos:start="5:16" pos:end="5:20">ticks</name><parameter_list pos:start="5:21" pos:end="5:22">()</parameter_list> <block pos:start="5:24" pos:end="5:40">{<block_content pos:start="5:25" pos:end="5:39"> <return pos:start="5:26" pos:end="5:38">return <expr pos:start="5:33" pos:end="5:37"><name pos:start="5:33" pos:end="5:37">ticks</name></expr>;</return> </block_content>}</block></function>
}</block></class>
</unit>

</unit>
]=])

    file(WRITE "${WORK_DIR}/input.xml" "${INPUT}")

    run_stereocode(input.xml -f -d -b)
    expect_exit(0)

    # The columns after the name: stereotypes, line, signature, language, parameters, return type, specifiers, external calls,
    # internal calls, and attributes
    set(typeColumns [=["Report.cs","Report","[^"]*","N/A","N/A","False","N/A","Report.cs"]=])
    expect_row(input.stereotypes.csv "${typeColumns}"
               [=[,"Total","[^"]*","6","Total\(\)","C#","\(\)","int","public","N/A","N/A","\[System\.Obsolete\(""Use Sum""\)\]",]=])
    expect_row(input.stereotypes.csv "${typeColumns}"
               [=[,"Twice","[^"]*","8","Twice\(\)","C#","\(\)","int","public","Double\(_\)","Total\(\)","N/A",]=])
    expect_row(input.stereotypes.csv [=["Clock.java","Clock","[^"]*","N/A","N/A","False","N/A","Clock.java"]=]
               [=[,"ticks","[^"]*","5","ticks\(\)","Java","\(\)","int","public","N/A","N/A","@Deprecated",]=])
    # A static method takes the columns of its class in the report of the free functions
    expect_row(input.free_functions.stereotypes.csv "${typeColumns}"
               [=[,"Double","[^"]*","10","Double\(int\)","C#","\(int value\)","int","private static","N/A","N/A","N/A",]=])
endfunction()

# Gets a row of a text report, with the first column filled with spaces to 70 characters
function(txt_row first second result)
    string(LENGTH "${first}" length)
    math(EXPR padding "70 - ${length}")
    string(REPEAT " " ${padding} spaces)
    set(${result} "${first}${spaces}${second}\n" PARENT_SCOPE)
endfunction()

# With -x, the text reports of the ICSME 2024 paper sit beside the srcML output archive and take its name like the CSV reports
# Each type gets a block with its name, its stereotypes, and its methods, closed by a line of dashes, and -f adds the report of the free functions
# The first column is 70 characters wide, a longer name keeps one space before the stereotypes, and a name over two lines takes one line
# A report that cannot be created stops the run with an error that names the report, and the run writes no output
#
# The files of names.xml:
#   template<typename T, typename U> class Pair {};       class ThermometerCalibrationRecordForTheNorthernWeatherStationNetworkArchive2026 {
#   template<> class Pair<int,                                private int value;
#                        long> {                              public int getValue() { return value; }
#       int first;                                        }
#   public:
#       int getFirst() const { return first; }
#   };
#   class E {
#       int x;
#   };
function(check_txt_report)
    set(NAMES_INPUT [=[
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<unit xmlns="http://www.srcML.org/srcML/src" revision="1.0.0">

<unit revision="1.0.0" language="C++" filename="pair.cpp" hash="d495a9654bcf3ef3ef5c55fbbe419a942b05b00b"><class><template>template<parameter_list>&lt;<parameter><type><name>typename</name></type> <name>T</name></parameter>, <parameter><type><name>typename</name></type> <name>U</name></parameter>&gt;</parameter_list></template> class <name>Pair</name> <block>{<private type="default"/>}</block>;</class>
<class><template>template<parameter_list>&lt;&gt;</parameter_list></template> class <name><name>Pair</name><argument_list type="generic">&lt;<argument><expr><name>int</name></expr></argument>,
                     <argument><expr><name>long</name></expr></argument>&gt;</argument_list></name> <block>{<private type="default">
    <decl_stmt><decl><type><name>int</name></type> <name>first</name></decl>;</decl_stmt>
</private><public>public:
    <function><type><name>int</name></type> <name>getFirst</name><parameter_list>()</parameter_list> <specifier>const</specifier> <block>{<block_content> <return>return <expr><name>first</name></expr>;</return> </block_content>}</block></function>
</public>}</block>;</class>
<class>class <name>E</name> <block>{<private type="default">
    <decl_stmt><decl><type><name>int</name></type> <name>x</name></decl>;</decl_stmt>
</private>}</block>;</class>
</unit>

<unit revision="1.0.0" language="Java" filename="Long.java" hash="0fca5a3fe13024ff699b5cefe13528bf6364be57"><class>class <name>ThermometerCalibrationRecordForTheNorthernWeatherStationNetworkArchive2026</name> <block>{
    <decl_stmt><decl><type><specifier>private</specifier> <name>int</name></type> <name>value</name></decl>;</decl_stmt>
    <function><type><specifier>public</specifier> <name>int</name></type> <name>getValue</name><parameter_list>()</parameter_list> <block>{<block_content> <return>return <expr><name>value</name></expr>;</return> </block_content>}</block></function>
}</block></class>
</unit>

</unit>
]=])

    string(REPEAT "-" 140 SEPARATOR)
    txt_row("Class Name:" "Class Stereotype:" CLASS_HEADER)
    txt_row("Method Name:" "Method Stereotype:" METHOD_HEADER)
    txt_row("Free Function Name:" "Free Function Stereotype:" FREE_FUNCTION_HEADER)

    txt_row("A" "data-provider data-class small-class" ROW_A)
    txt_row("getX" "get" ROW_GET_X)
    txt_row("twice" "property" ROW_TWICE)
    set(SAMPLE_TXT "${CLASS_HEADER}${ROW_A}\n${METHOD_HEADER}${ROW_GET_X}${SEPARATOR}\n")
    set(SAMPLE_FREE_FUNCTIONS_TXT "${FREE_FUNCTION_HEADER}${ROW_TWICE}${SEPARATOR}\n")

    txt_row("Pair" "empty" ROW_PAIR)
    txt_row("Pair<int, long>" "data-provider data-class small-class" ROW_PAIR_SPECIALIZATION)
    txt_row("getFirst" "get" ROW_GET_FIRST)
    txt_row("E" "empty" ROW_E)
    txt_row("getValue" "get" ROW_GET_VALUE)
    set(ROW_LONG_NAME "ThermometerCalibrationRecordForTheNorthernWeatherStationNetworkArchive2026 data-provider data-class small-class\n")
    set(NAMES_TXT
        "${CLASS_HEADER}${ROW_PAIR}\n${METHOD_HEADER}${SEPARATOR}\n"
        "${CLASS_HEADER}${ROW_PAIR_SPECIALIZATION}\n${METHOD_HEADER}${ROW_GET_FIRST}${SEPARATOR}\n"
        "${CLASS_HEADER}${ROW_E}\n${METHOD_HEADER}${SEPARATOR}\n"
        "${CLASS_HEADER}${ROW_LONG_NAME}\n${METHOD_HEADER}${ROW_GET_VALUE}${SEPARATOR}\n")
    string(CONCAT NAMES_TXT ${NAMES_TXT})

    file(MAKE_DIRECTORY "${WORK_DIR}/results")
    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")
    file(WRITE "${WORK_DIR}/names.xml" "${NAMES_INPUT}")

    run_stereocode(--help)
    expect_exit(0)
    if(NOT RUN_OUTPUT MATCHES "\n  -x, +--txt-report +Writes a text report of the stereotypes")
        message(FATAL_ERROR "The help does not describe -x:\n${RUN_OUTPUT}")
    endif()

    run_stereocode(input.xml -f -x)
    expect_exit(0)
    expect_file_content("${WORK_DIR}/input.stereotypes.txt" "${SAMPLE_TXT}")
    expect_file_content("${WORK_DIR}/input.free_functions.stereotypes.txt" "${SAMPLE_FREE_FUNCTIONS_TXT}")
    expect_file_content("${WORK_DIR}/input.stereotypes.xml" "${SAMPLE_OUTPUT}")
    expect_missing("${WORK_DIR}/input.stereotypes.csv")

    # Without -f, the run writes no report of the free functions, and -r adds the CSV reports to the text reports
    run_stereocode(input.xml -x -r -o results/types.xml)
    expect_exit(0)
    expect_file_content("${WORK_DIR}/results/types.stereotypes.txt" "${SAMPLE_TXT}")
    expect_file_content("${WORK_DIR}/results/types.stereotypes.csv" "${SAMPLE_CSV}")
    expect_missing("${WORK_DIR}/results/types.free_functions.stereotypes.txt")

    # With -d, the text reports are the only output, and -d without a report names -x among the reports
    run_stereocode(input.xml -d -x -f -o results/only_reports.xml)
    expect_exit(0)
    expect_file_content("${WORK_DIR}/results/only_reports.stereotypes.txt" "${SAMPLE_TXT}")
    expect_file_content("${WORK_DIR}/results/only_reports.free_functions.stereotypes.txt" "${SAMPLE_FREE_FUNCTIONS_TXT}")
    expect_missing("${WORK_DIR}/results/only_reports.xml")

    run_stereocode(input.xml -d -o results/nothing.xml)
    expect_error()
    if(NOT RUN_ERROR MATCHES "--txt-report \\(-x\\)")
        message(FATAL_ERROR "The error of -d without a report does not name -x: ${RUN_ERROR}")
    endif()
    expect_missing("${WORK_DIR}/results/nothing.stereotypes.txt")

    # Types without methods, a name over two lines, and a name of more than 70 characters
    run_stereocode(names.xml -d -x)
    expect_exit(0)
    expect_file_content("${WORK_DIR}/names.stereotypes.txt" "${NAMES_TXT}")

    # An output that cannot be created, as a JSON report in a missing folder, stops the run, which removes the text reports created before it
    file(MAKE_DIRECTORY "${WORK_DIR}/results")
    run_stereocode(input.xml -f -x -r -o results/blocked.xml -n missing/blocked.json)
    expect_error()
    if(NOT RUN_ERROR MATCHES "missing/blocked.json")
        message(FATAL_ERROR "The error does not name the JSON report: ${RUN_ERROR}")
    endif()
    foreach(output blocked.xml blocked.stereotypes.csv blocked.stereotypes.txt blocked.free_functions.stereotypes.txt)
        expect_missing("${WORK_DIR}/results/${output}")
    endforeach()
    expect_no_temporary_file("${WORK_DIR}/results")

    # A folder in place of a report keeps the report from replacing it, and the srcML output archive then stays a temporary file
    file(MAKE_DIRECTORY "${WORK_DIR}/results/moved.stereotypes.txt")
    run_stereocode(input.xml -x -o results/moved.xml)
    expect_error()
    if(NOT RUN_ERROR MATCHES "results/moved.stereotypes.txt")
        message(FATAL_ERROR "The error does not name the text report: ${RUN_ERROR}")
    endif()
    expect_missing("${WORK_DIR}/results/moved.xml")
    expect_no_temporary_file("${WORK_DIR}/results")
endfunction()

# Gets the value of a column of a CSV row whose values are each quoted, with each doubled quote undone
function(csv_field row index outVar)
    set(rest "${row}")
    foreach(column RANGE ${index})
        if(NOT rest MATCHES "^\"(([^\"]|\"\")*)\"(,|$)")
            message(FATAL_ERROR "No column ${index} in the row\n${row}")
        endif()
        set(value "${CMAKE_MATCH_1}")
        string(LENGTH "${CMAKE_MATCH_0}" consumed)
        string(SUBSTRING "${rest}" ${consumed} -1 rest)
    endforeach()
    string(REPLACE "\"\"" "\"" value "${value}")
    set(${outVar} "${value}" PARENT_SCOPE)
endfunction()

# Fails unless the row of a verbose report with a type name and a function name holds the expected value in each named column,
# given as pairs of a column name and a value after the two names
function(expect_columns report typeName functionName)
    file(READ "${WORK_DIR}/${report}" content)
    # A semicolon separates the items of a CMake list, so it waits in a placeholder while the rows are a list
    string(REPLACE ";" "<semicolon>" content "${content}")
    string(REGEX MATCHALL "[^\n]+" rows "${content}")
    list(POP_FRONT rows header)
    string(REPLACE "," ";" columnNames "${header}")

    foreach(row IN LISTS rows)
        csv_field("${row}" 1 rowType)
        csv_field("${row}" 8 rowFunction)
        if(rowType STREQUAL typeName AND rowFunction STREQUAL functionName)
            set(found "${row}")
            break()
        endif()
    endforeach()
    if(NOT DEFINED found)
        message(FATAL_ERROR "No row of ${typeName} and ${functionName} in ${report}:\n${content}")
    endif()

    set(pairs ${ARGN})
    while(pairs)
        list(POP_FRONT pairs columnName expected)
        list(FIND columnNames "${columnName}" index)
        if(index EQUAL -1)
            message(FATAL_ERROR "No column ${columnName} in the header of ${report}")
        endif()
        csv_field("${found}" ${index} actual)
        string(REPLACE "<semicolon>" ";" actual "${actual}")
        if(NOT actual STREQUAL expected)
            message(FATAL_ERROR "Column ${columnName} of ${typeName} ${functionName} holds '${actual}', expected '${expected}':\n${found}")
        endif()
    endwhile()
endfunction()

# The archive of srcml --position for these files, with the facts that the checks of the detailed reports read
#
#   facts.cpp   class Logger { public: void write(int v); };
#               class Point { int x; const char* label; Logger log;
#               public: Point(int v) : x(v) {}
#                       [[nodiscard]] virtual int getX() const { return x; }
#                       const char* name() const { return label; }
#                       static inline Point origin() { return Point(0); }
#                       void moveBy(Point& other) { x += other.getX(); other.x = x; log.write(x); } };
#               class Shape { public: virtual int area() const; };
#               class Square : public Shape { int side; public: auto area() const -> int override { return side * side; } };
#   Clock.java  public class Clock { private int ticks; public Clock() { ticks = 0; }
#                   public static Clock start() { java.util.List<Integer> list = new java.util.ArrayList<>(); list.add(1); System.gc(); return new Clock(); } }
#   cart.py     class Cart:  def __init__(self): self.items = []; self.total = 0
#                            def add(self, item: Item, count): self.items.append(item); self.total += count
#   Account.cs  public class Account { private int balance; public int Balance { get { return balance; } set { balance = value; } } }
set(FACTS_INPUT [=[
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<unit xmlns="http://www.srcML.org/srcML/src" xmlns:pos="http://www.srcML.org/srcML/position" revision="1.0.0" pos:tabs="8">

<unit revision="1.0.0" language="C++" filename="facts.cpp" pos:tabs="8"><class pos:start="1:1" pos:end="1:44">class <name pos:start="1:7" pos:end="1:12">Logger</name> <block pos:start="1:14" pos:end="1:43">{<private type="default" pos:start="1:15" pos:end="1:15"> </private><public pos:start="1:16" pos:end="1:42">public: <function_decl pos:start="1:24" pos:end="1:41"><type pos:start="1:24" pos:end="1:27"><name pos:start="1:24" pos:end="1:27">void</name></type> <name pos:start="1:29" pos:end="1:33">write</name><parameter_list pos:start="1:34" pos:end="1:40">(<parameter pos:start="1:35" pos:end="1:39"><decl pos:start="1:35" pos:end="1:39"><type pos:start="1:35" pos:end="1:37"><name pos:start="1:35" pos:end="1:37">int</name></type> <name pos:start="1:39" pos:end="1:39">v</name></decl></parameter>)</parameter_list>;</function_decl> </public>}</block>;</class>
<class pos:start="2:1" pos:end="12:2">class <name pos:start="2:7" pos:end="2:11">Point</name> <block pos:start="2:13" pos:end="12:1">{<private type="default" pos:start="2:14" pos:end="6:0">
    <decl_stmt pos:start="3:5" pos:end="3:10"><decl pos:start="3:5" pos:end="3:9"><type pos:start="3:5" pos:end="3:7"><name pos:start="3:5" pos:end="3:7">int</name></type> <name pos:start="3:9" pos:end="3:9">x</name></decl>;</decl_stmt>
    <decl_stmt pos:start="4:5" pos:end="4:22"><decl pos:start="4:5" pos:end="4:21"><type pos:start="4:5" pos:end="4:15"><specifier pos:start="4:5" pos:end="4:9">const</specifier> <name pos:start="4:11" pos:end="4:14">char</name><modifier pos:start="4:15" pos:end="4:15">*</modifier></type> <name pos:start="4:17" pos:end="4:21">label</name></decl>;</decl_stmt>
    <decl_stmt pos:start="5:5" pos:end="5:15"><decl pos:start="5:5" pos:end="5:14"><type pos:start="5:5" pos:end="5:10"><name pos:start="5:5" pos:end="5:10">Logger</name></type> <name pos:start="5:12" pos:end="5:14">log</name></decl>;</decl_stmt>
</private><public pos:start="6:1" pos:end="12:0">public:
    <constructor pos:start="7:5" pos:end="7:26"><name pos:start="7:5" pos:end="7:9">Point</name><parameter_list pos:start="7:10" pos:end="7:16">(<parameter pos:start="7:11" pos:end="7:15"><decl pos:start="7:11" pos:end="7:15"><type pos:start="7:11" pos:end="7:13"><name pos:start="7:11" pos:end="7:13">int</name></type> <name pos:start="7:15" pos:end="7:15">v</name></decl></parameter>)</parameter_list> <member_init_list pos:start="7:18" pos:end="7:24">: <call pos:start="7:20" pos:end="7:23"><name pos:start="7:20" pos:end="7:20">x</name><argument_list pos:start="7:21" pos:end="7:23">(<argument pos:start="7:22" pos:end="7:22"><expr pos:start="7:22" pos:end="7:22"><name pos:start="7:22" pos:end="7:22">v</name></expr></argument>)</argument_list></call> </member_init_list><block pos:start="7:25" pos:end="7:26">{<block_content/>}</block></constructor>
    <function pos:start="8:5" pos:end="8:56"><attribute pos:start="8:5" pos:end="8:17">[[<expr pos:start="8:7" pos:end="8:15"><name pos:start="8:7" pos:end="8:15">nodiscard</name></expr>]]</attribute> <type pos:start="8:19" pos:end="8:29"><specifier pos:start="8:19" pos:end="8:25">virtual</specifier> <name pos:start="8:27" pos:end="8:29">int</name></type> <name pos:start="8:31" pos:end="8:34">getX</name><parameter_list pos:start="8:35" pos:end="8:36">()</parameter_list> <specifier pos:start="8:38" pos:end="8:42">const</specifier> <block pos:start="8:44" pos:end="8:56">{<block_content pos:start="8:45" pos:end="8:55"> <return pos:start="8:46" pos:end="8:54">return <expr pos:start="8:53" pos:end="8:53"><name pos:start="8:53" pos:end="8:53">x</name></expr>;</return> </block_content>}</block></function>
    <function pos:start="9:5" pos:end="9:46"><type pos:start="9:5" pos:end="9:15"><specifier pos:start="9:5" pos:end="9:9">const</specifier> <name pos:start="9:11" pos:end="9:14">char</name><modifier pos:start="9:15" pos:end="9:15">*</modifier></type> <name pos:start="9:17" pos:end="9:20">name</name><parameter_list pos:start="9:21" pos:end="9:22">()</parameter_list> <specifier pos:start="9:24" pos:end="9:28">const</specifier> <block pos:start="9:30" pos:end="9:46">{<block_content pos:start="9:31" pos:end="9:45"> <return pos:start="9:32" pos:end="9:44">return <expr pos:start="9:39" pos:end="9:43"><name pos:start="9:39" pos:end="9:43">label</name></expr>;</return> </block_content>}</block></function>
    <function pos:start="10:5" pos:end="10:53"><type pos:start="10:5" pos:end="10:23"><specifier pos:start="10:5" pos:end="10:10">static</specifier> <specifier pos:start="10:12" pos:end="10:17">inline</specifier> <name pos:start="10:19" pos:end="10:23">Point</name></type> <name pos:start="10:25" pos:end="10:30">origin</name><parameter_list pos:start="10:31" pos:end="10:32">()</parameter_list> <block pos:start="10:34" pos:end="10:53">{<block_content pos:start="10:35" pos:end="10:52"> <return pos:start="10:36" pos:end="10:51">return <expr pos:start="10:43" pos:end="10:50"><call pos:start="10:43" pos:end="10:50"><name pos:start="10:43" pos:end="10:47">Point</name><argument_list pos:start="10:48" pos:end="10:50">(<argument pos:start="10:49" pos:end="10:49"><expr pos:start="10:49" pos:end="10:49"><literal type="number" pos:start="10:49" pos:end="10:49">0</literal></expr></argument>)</argument_list></call></expr>;</return> </block_content>}</block></function>
    <function pos:start="11:5" pos:end="11:79"><type pos:start="11:5" pos:end="11:8"><name pos:start="11:5" pos:end="11:8">void</name></type> <name pos:start="11:10" pos:end="11:15">moveBy</name><parameter_list pos:start="11:16" pos:end="11:29">(<parameter pos:start="11:17" pos:end="11:28"><decl pos:start="11:17" pos:end="11:28"><type pos:start="11:17" pos:end="11:22"><name pos:start="11:17" pos:end="11:21">Point</name><modifier pos:start="11:22" pos:end="11:22">&amp;</modifier></type> <name pos:start="11:24" pos:end="11:28">other</name></decl></parameter>)</parameter_list> <block pos:start="11:31" pos:end="11:79">{<block_content pos:start="11:32" pos:end="11:78"> <expr_stmt pos:start="11:33" pos:end="11:50"><expr pos:start="11:33" pos:end="11:49"><name pos:start="11:33" pos:end="11:33">x</name> <operator pos:start="11:35" pos:end="11:36">+=</operator> <call pos:start="11:38" pos:end="11:49"><name pos:start="11:38" pos:end="11:47"><name pos:start="11:38" pos:end="11:42">other</name><operator pos:start="11:43" pos:end="11:43">.</operator><name pos:start="11:44" pos:end="11:47">getX</name></name><argument_list pos:start="11:48" pos:end="11:49">()</argument_list></call></expr>;</expr_stmt> <expr_stmt pos:start="11:52" pos:end="11:63"><expr pos:start="11:52" pos:end="11:62"><name pos:start="11:52" pos:end="11:58"><name pos:start="11:52" pos:end="11:56">other</name><operator pos:start="11:57" pos:end="11:57">.</operator><name pos:start="11:58" pos:end="11:58">x</name></name> <operator pos:start="11:60" pos:end="11:60">=</operator> <name pos:start="11:62" pos:end="11:62">x</name></expr>;</expr_stmt> <expr_stmt pos:start="11:65" pos:end="11:77"><expr pos:start="11:65" pos:end="11:76"><call pos:start="11:65" pos:end="11:76"><name pos:start="11:65" pos:end="11:73"><name pos:start="11:65" pos:end="11:67">log</name><operator pos:start="11:68" pos:end="11:68">.</operator><name pos:start="11:69" pos:end="11:73">write</name></name><argument_list pos:start="11:74" pos:end="11:76">(<argument pos:start="11:75" pos:end="11:75"><expr pos:start="11:75" pos:end="11:75"><name pos:start="11:75" pos:end="11:75">x</name></expr></argument>)</argument_list></call></expr>;</expr_stmt> </block_content>}</block></function>
</public>}</block>;</class>
<class pos:start="13:1" pos:end="13:50">class <name pos:start="13:7" pos:end="13:11">Shape</name> <block pos:start="13:13" pos:end="13:49">{<private type="default" pos:start="13:14" pos:end="13:14"> </private><public pos:start="13:15" pos:end="13:48">public: <function_decl pos:start="13:23" pos:end="13:47"><type pos:start="13:23" pos:end="13:33"><specifier pos:start="13:23" pos:end="13:29">virtual</specifier> <name pos:start="13:31" pos:end="13:33">int</name></type> <name pos:start="13:35" pos:end="13:38">area</name><parameter_list pos:start="13:39" pos:end="13:40">()</parameter_list> <specifier pos:start="13:42" pos:end="13:46">const</specifier>;</function_decl> </public>}</block>;</class>
<class pos:start="14:1" pos:end="14:108">class <name pos:start="14:7" pos:end="14:12">Square</name> <super_list pos:start="14:14" pos:end="14:27">: <super pos:start="14:16" pos:end="14:27"><specifier pos:start="14:16" pos:end="14:21">public</specifier> <name pos:start="14:23" pos:end="14:27">Shape</name></super></super_list> <block pos:start="14:29" pos:end="14:107">{<private type="default" pos:start="14:30" pos:end="14:40"> <decl_stmt pos:start="14:31" pos:end="14:39"><decl pos:start="14:31" pos:end="14:38"><type pos:start="14:31" pos:end="14:33"><name pos:start="14:31" pos:end="14:33">int</name></type> <name pos:start="14:35" pos:end="14:38">side</name></decl>;</decl_stmt> </private><public pos:start="14:41" pos:end="14:106">public: <function pos:start="14:49" pos:end="14:105"><type pos:start="14:49" pos:end="14:52"><name pos:start="14:49" pos:end="14:52">auto</name></type> <name pos:start="14:54" pos:end="14:57">area</name><parameter_list pos:start="14:58" pos:end="14:59">()</parameter_list> <specifier pos:start="14:61" pos:end="14:65">const</specifier> -&gt; <type pos:start="14:70" pos:end="14:81"><name pos:start="14:70" pos:end="14:72">int</name> <name pos:start="14:74" pos:end="14:81">override</name></type> <block pos:start="14:83" pos:end="14:105">{<block_content pos:start="14:84" pos:end="14:104"> <return pos:start="14:85" pos:end="14:103">return <expr pos:start="14:92" pos:end="14:102"><name pos:start="14:92" pos:end="14:95">side</name> <operator pos:start="14:97" pos:end="14:97">*</operator> <name pos:start="14:99" pos:end="14:102">side</name></expr>;</return> </block_content>}</block></function> </public>}</block>;</class>
</unit>

<unit revision="1.0.0" language="Java" filename="Clock.java" pos:tabs="8"><class pos:start="1:1" pos:end="5:1"><specifier pos:start="1:1" pos:end="1:6">public</specifier> class <name pos:start="1:14" pos:end="1:18">Clock</name> <block pos:start="1:20" pos:end="5:1">{
    <decl_stmt pos:start="2:5" pos:end="2:22"><decl pos:start="2:5" pos:end="2:21"><type pos:start="2:5" pos:end="2:15"><specifier pos:start="2:5" pos:end="2:11">private</specifier> <name pos:start="2:13" pos:end="2:15">int</name></type> <name pos:start="2:17" pos:end="2:21">ticks</name></decl>;</decl_stmt>
    <constructor pos:start="3:5" pos:end="3:33"><specifier pos:start="3:5" pos:end="3:10">public</specifier> <name pos:start="3:12" pos:end="3:16">Clock</name><parameter_list pos:start="3:17" pos:end="3:18">()</parameter_list> <block pos:start="3:20" pos:end="3:33">{<block_content pos:start="3:21" pos:end="3:32"> <expr_stmt pos:start="3:22" pos:end="3:31"><expr pos:start="3:22" pos:end="3:30"><name pos:start="3:22" pos:end="3:26">ticks</name> <operator pos:start="3:28" pos:end="3:28">=</operator> <literal type="number" pos:start="3:30" pos:end="3:30">0</literal></expr>;</expr_stmt> </block_content>}</block></constructor>
    <function pos:start="4:5" pos:end="4:141"><type pos:start="4:5" pos:end="4:23"><specifier pos:start="4:5" pos:end="4:10">public</specifier> <specifier pos:start="4:12" pos:end="4:17">static</specifier> <name pos:start="4:19" pos:end="4:23">Clock</name></type> <name pos:start="4:25" pos:end="4:29">start</name><parameter_list pos:start="4:30" pos:end="4:31">()</parameter_list> <block pos:start="4:33" pos:end="4:141">{<block_content pos:start="4:34" pos:end="4:140"> <decl_stmt pos:start="4:35" pos:end="4:93"><decl pos:start="4:35" pos:end="4:92"><type pos:start="4:35" pos:end="4:57"><name pos:start="4:35" pos:end="4:57"><name pos:start="4:35" pos:end="4:38">java</name><operator pos:start="4:39" pos:end="4:39">.</operator><name pos:start="4:40" pos:end="4:43">util</name><operator pos:start="4:44" pos:end="4:44">.</operator><name pos:start="4:45" pos:end="4:57"><name pos:start="4:45" pos:end="4:48">List</name><argument_list type="generic" pos:start="4:49" pos:end="4:57">&lt;<argument pos:start="4:50" pos:end="4:56"><name pos:start="4:50" pos:end="4:56">Integer</name></argument>&gt;</argument_list></name></name></type> <name pos:start="4:59" pos:end="4:62">list</name> <init pos:start="4:64" pos:end="4:92">= <expr pos:start="4:66" pos:end="4:92"><operator pos:start="4:66" pos:end="4:68">new</operator> <call pos:start="4:70" pos:end="4:92"><name pos:start="4:70" pos:end="4:90"><name pos:start="4:70" pos:end="4:73">java</name><operator pos:start="4:74" pos:end="4:74">.</operator><name pos:start="4:75" pos:end="4:78">util</name><operator pos:start="4:79" pos:end="4:79">.</operator><name pos:start="4:80" pos:end="4:90"><name pos:start="4:80" pos:end="4:88">ArrayList</name><argument_list type="generic" pos:start="4:89" pos:end="4:90">&lt;&gt;</argument_list></name></name><argument_list pos:start="4:91" pos:end="4:92">()</argument_list></call></expr></init></decl>;</decl_stmt> <expr_stmt pos:start="4:95" pos:end="4:106"><expr pos:start="4:95" pos:end="4:105"><call pos:start="4:95" pos:end="4:105"><name pos:start="4:95" pos:end="4:102"><name pos:start="4:95" pos:end="4:98">list</name><operator pos:start="4:99" pos:end="4:99">.</operator><name pos:start="4:100" pos:end="4:102">add</name></name><argument_list pos:start="4:103" pos:end="4:105">(<argument pos:start="4:104" pos:end="4:104"><expr pos:start="4:104" pos:end="4:104"><literal type="number" pos:start="4:104" pos:end="4:104">1</literal></expr></argument>)</argument_list></call></expr>;</expr_stmt> <expr_stmt pos:start="4:108" pos:end="4:119"><expr pos:start="4:108" pos:end="4:118"><call pos:start="4:108" pos:end="4:118"><name pos:start="4:108" pos:end="4:116"><name pos:start="4:108" pos:end="4:113">System</name><operator pos:start="4:114" pos:end="4:114">.</operator><name pos:start="4:115" pos:end="4:116">gc</name></name><argument_list pos:start="4:117" pos:end="4:118">()</argument_list></call></expr>;</expr_stmt> <return pos:start="4:121" pos:end="4:139">return <expr pos:start="4:128" pos:end="4:138"><operator pos:start="4:128" pos:end="4:130">new</operator> <call pos:start="4:132" pos:end="4:138"><name pos:start="4:132" pos:end="4:136">Clock</name><argument_list pos:start="4:137" pos:end="4:138">()</argument_list></call></expr>;</return> </block_content>}</block></function>
}</block></class>
</unit>

<unit revision="1.0.0" language="Python" filename="cart.py" pos:tabs="8"><class pos:start="1:1" pos:end="9:0">class <name pos:start="1:7" pos:end="1:10">Cart</name><block pos:start="1:11" pos:end="9:0">:<block_content pos:start="1:12" pos:end="9:0">
    <function pos:start="2:5" pos:end="5:0">def <name pos:start="2:9" pos:end="2:16">__init__</name><parameter_list pos:start="2:17" pos:end="2:22">(<parameter pos:start="2:18" pos:end="2:21"><name pos:start="2:18" pos:end="2:21">self</name></parameter>)</parameter_list><block pos:start="2:23" pos:end="5:0">:<block_content pos:start="2:24" pos:end="5:0">
        <expr_stmt pos:start="3:9" pos:end="3:23"><expr pos:start="3:9" pos:end="3:23"><name pos:start="3:9" pos:end="3:18"><name pos:start="3:9" pos:end="3:12">self</name><operator pos:start="3:13" pos:end="3:13">.</operator><name pos:start="3:14" pos:end="3:18">items</name></name> <operator pos:start="3:20" pos:end="3:20">=</operator> <array pos:start="3:22" pos:end="3:23">[]</array></expr></expr_stmt>
        <expr_stmt pos:start="4:9" pos:end="4:22"><expr pos:start="4:9" pos:end="4:22"><name pos:start="4:9" pos:end="4:18"><name pos:start="4:9" pos:end="4:12">self</name><operator pos:start="4:13" pos:end="4:13">.</operator><name pos:start="4:14" pos:end="4:18">total</name></name> <operator pos:start="4:20" pos:end="4:20">=</operator> <literal type="number" pos:start="4:22" pos:end="4:22">0</literal></expr></expr_stmt>
</block_content></block></function>
    <function pos:start="6:5" pos:end="9:0">def <name pos:start="6:9" pos:end="6:11">add</name><parameter_list pos:start="6:12" pos:end="6:36">(<parameter pos:start="6:13" pos:end="6:16"><name pos:start="6:13" pos:end="6:16">self</name></parameter>, <parameter pos:start="6:19" pos:end="6:28"><name pos:start="6:19" pos:end="6:22">item</name><annotation pos:start="6:23" pos:end="6:28">: <expr pos:start="6:25" pos:end="6:28"><name pos:start="6:25" pos:end="6:28">Item</name></expr></annotation></parameter>, <parameter pos:start="6:31" pos:end="6:35"><name pos:start="6:31" pos:end="6:35">count</name></parameter>)</parameter_list><block pos:start="6:37" pos:end="9:0">:<block_content pos:start="6:38" pos:end="9:0">
        <expr_stmt pos:start="7:9" pos:end="7:31"><expr pos:start="7:9" pos:end="7:31"><call pos:start="7:9" pos:end="7:31"><name pos:start="7:9" pos:end="7:25"><name pos:start="7:9" pos:end="7:12">self</name><operator pos:start="7:13" pos:end="7:13">.</operator><name pos:start="7:14" pos:end="7:18">items</name><operator pos:start="7:19" pos:end="7:19">.</operator><name pos:start="7:20" pos:end="7:25">append</name></name><argument_list pos:start="7:26" pos:end="7:31">(<argument pos:start="7:27" pos:end="7:30"><expr pos:start="7:27" pos:end="7:30"><name pos:start="7:27" pos:end="7:30">item</name></expr></argument>)</argument_list></call></expr></expr_stmt>
        <expr_stmt pos:start="8:9" pos:end="8:27"><expr pos:start="8:9" pos:end="8:27"><name pos:start="8:9" pos:end="8:18"><name pos:start="8:9" pos:end="8:12">self</name><operator pos:start="8:13" pos:end="8:13">.</operator><name pos:start="8:14" pos:end="8:18">total</name></name> <operator pos:start="8:20" pos:end="8:21">+=</operator> <name pos:start="8:23" pos:end="8:27">count</name></expr></expr_stmt>
</block_content></block></function></block_content></block></class></unit>

<unit revision="1.0.0" language="C#" filename="Account.cs" pos:tabs="8"><class pos:start="1:1" pos:end="4:1"><specifier pos:start="1:1" pos:end="1:6">public</specifier> class <name pos:start="1:14" pos:end="1:20">Account</name> <block pos:start="1:22" pos:end="4:1">{
    <decl_stmt pos:start="2:5" pos:end="2:24"><decl pos:start="2:5" pos:end="2:23"><type pos:start="2:5" pos:end="2:15"><specifier pos:start="2:5" pos:end="2:11">private</specifier> <name pos:start="2:13" pos:end="2:15">int</name></type> <name pos:start="2:17" pos:end="2:23">balance</name></decl>;</decl_stmt>
    <property pos:start="3:5" pos:end="3:75"><type pos:start="3:5" pos:end="3:14"><specifier pos:start="3:5" pos:end="3:10">public</specifier> <name pos:start="3:12" pos:end="3:14">int</name></type> <name pos:start="3:16" pos:end="3:22">Balance</name> <block pos:start="3:24" pos:end="3:75">{ <function pos:start="3:26" pos:end="3:48"><name pos:start="3:26" pos:end="3:28">get</name> <block pos:start="3:30" pos:end="3:48">{<block_content pos:start="3:31" pos:end="3:47"> <return pos:start="3:32" pos:end="3:46">return <expr pos:start="3:39" pos:end="3:45"><name pos:start="3:39" pos:end="3:45">balance</name></expr>;</return> </block_content>}</block></function> <function pos:start="3:50" pos:end="3:73"><name pos:start="3:50" pos:end="3:52">set</name> <block pos:start="3:54" pos:end="3:73">{<block_content pos:start="3:55" pos:end="3:72"> <expr_stmt pos:start="3:56" pos:end="3:71"><expr pos:start="3:56" pos:end="3:70"><name pos:start="3:56" pos:end="3:62">balance</name> <operator pos:start="3:64" pos:end="3:64">=</operator> <name pos:start="3:66" pos:end="3:70">value</name></expr>;</expr_stmt> </block_content>}</block></function> }</block></property>
}</block></class>
</unit>

</unit>
]=])

# The columns after those of Stereocode 1.0 give the facts of each type and function that the rules read, by name: the data members, the
# parameters, and the globals that a function uses and writes, its calls on data members, its created objects, what its returns give
# back, and the types of other classes that make it a collaborator, while a constructor takes its signature and these facts as well
function(check_verbose_csv_facts)
    file(WRITE "${WORK_DIR}/input.xml" "${FACTS_INPUT}")

    run_stereocode(input.xml -f -d -b)
    expect_exit(0)

    expect_columns(input.stereotypes.csv Logger N/A type_kind class type_line_number 1 type_method_count 0 type_data_members N/A)
    expect_columns(input.stereotypes.csv Point Point
                   type_line_number 2 type_method_count 3 type_data_members "label log x"
                   function_signature "Point(int)" function_return_type N/A function_end_line_number 7 function_parameter_count 1
                   function_data_members_written x function_field_used True function_fields_modified True)
    expect_columns(input.stereotypes.csv Point getX
                   function_return_type int function_specifiers "virtual const" function_attributes "[[nodiscard]]" function_data_members_used x
                   function_returns data-member)
    expect_columns(input.stereotypes.csv Point name function_return_type "const char*" function_specifiers const)
    expect_columns(input.stereotypes.csv Square area function_return_type int function_specifiers "const override")
    expect_columns(input.stereotypes.csv Point moveBy
                   function_signature "moveBy(Point&)" function_external_calls "other.getX()" function_internal_calls N/A
                   function_calls_on_fields True function_calls_on_data_members "log.write(_)" function_data_members_used "log x"
                   function_data_members_written x function_parameters_used other function_parameters_written other
                   function_collaborator_types Logger)
    expect_columns(input.stereotypes.csv Clock Clock
                   function_specifiers public function_statement_count 1 function_data_members_used ticks function_data_members_written ticks)
    expect_columns(input.stereotypes.csv Cart __init__ function_signature "__init__()" function_data_members_written "items total")
    expect_columns(input.stereotypes.csv Cart add
                   function_signature "add(Item,_)" function_parameter_count 2 function_data_members_used "items total"
                   function_data_members_written total function_calls_on_data_members "self.items.append(_)" function_parameters_used "count item")
    expect_columns(input.stereotypes.csv Account Balance.get function_signature Balance.get function_return_type int)
    expect_columns(input.stereotypes.csv Account Balance.set function_return_type void function_data_members_written balance)

    # A static method takes the columns of its class, and its calls with an object stand among the calls to other code
    expect_columns(input.free_functions.stereotypes.csv Point origin
                   function_return_type Point function_specifiers "static inline" function_internal_calls "Point(_)" function_collaborator_types N/A)
    expect_columns(input.free_functions.stereotypes.csv Clock start
                   function_external_calls "list.add(_) System.gc()" function_created_objects "java.util.ArrayList Clock"
                   function_returns "created-object expression" function_specifiers "public static")
endfunction()

# Gets a value of a JSON text by the names and positions on the way to it, as json_value(report result types 0 name)
function(json_value json result)
    string(JSON value ERROR_VARIABLE error GET "${json}" ${ARGN})
    if(error)
        message(FATAL_ERROR "The JSON report has no value at '${ARGN}': ${error}")
    endif()
    set(${result} "${value}" PARENT_SCOPE)
endfunction()

# Fails unless the value of a JSON text at the names and positions is the expected text, where a list is written as its JSON array
function(expect_json json expected)
    json_value("${json}" value ${ARGN})
    if(NOT "${value}" STREQUAL "${expected}")
        message(FATAL_ERROR "The JSON report holds '${value}' at '${ARGN}', expected '${expected}'")
    endif()
endfunction()

# -n writes one JSON document with the version, each labeled type with its methods, and each free function, with null for a fact that the
# archive lacks, as a line without srcml --position
# -n - sends the same document to standard output, which cannot take the output archive as well
function(check_json_report)
    set(EXPECTED_JSON [=[
{
  "stereocode_version": "<version>",
  "schema_version": 1,
  "types": [
    {
      "name": "A",
      "kind": "class",
      "stereotypes": ["data-provider", "data-class", "small-class"],
      "language": "C++",
      "file": "sample.cpp",
      "line": null,
      "elements": [{"unit": 1, "xpath": "/*/*[1]"}],
      "parents": [],
      "inherited_parents": [],
      "unknown_parent": false,
      "inherited_method_signatures": [],
      "method_count": 1,
      "data_members": ["x"],
      "methods": [
        {
          "name": "getX",
          "signature": "getX()",
          "stereotypes": ["get"],
          "language": "C++",
          "file": "sample.cpp",
          "line": null,
          "end_line": null,
          "element": {"unit": 1, "xpath": "/*/*[1]/*[2]/*[2]/*[1]"},
          "parameter_list": "()",
          "parameter_count": 0,
          "return_type": "int",
          "specifiers": ["const"],
          "attributes": [],
          "statement_count": 1,
          "object_state_used": true,
          "data_members_used": ["x"],
          "data_members_written": [],
          "parameters_used": [],
          "parameters_written": [],
          "globals_used": [],
          "globals_written": [],
          "calls_to_own_type": [],
          "calls_on_data_members": [],
          "calls_to_other_code": [],
          "created_objects": [],
          "returns": ["data-member"],
          "collaborator_types": []
        }
      ]
    }
  ],
  "free_functions": [
    {
      "name": "twice",
      "signature": "twice(int)",
      "stereotypes": ["property"],
      "type": null,
      "language": "C++",
      "file": "sample.cpp",
      "line": null,
      "end_line": null,
      "element": {"unit": 1, "xpath": "/*/*[2]"},
      "parameter_list": "(int v)",
      "parameter_count": 1,
      "return_type": "int",
      "specifiers": [],
      "attributes": [],
      "statement_count": 1,
      "object_state_used": false,
      "data_members_used": [],
      "data_members_written": [],
      "parameters_used": ["v"],
      "parameters_written": [],
      "globals_used": [],
      "globals_written": [],
      "calls_to_own_type": [],
      "calls_on_data_members": [],
      "calls_to_other_code": [],
      "created_objects": [],
      "returns": ["expression"],
      "collaborator_types": []
    }
  ]
}
]=])

    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")

    run_stereocode(input.xml -f -n facts.json)
    expect_exit(0)
    file(READ "${WORK_DIR}/facts.json" report)
    run_stereocode(--version)
    string(REGEX REPLACE "^Stereocode v([0-9.]+).*$" "\\1" version "${RUN_OUTPUT}")
    expect_json("${report}" "${version}" stereocode_version)
    string(REPLACE "\"stereocode_version\": \"${version}\"" "\"stereocode_version\": \"<version>\"" report "${report}")
    if(NOT report STREQUAL EXPECTED_JSON)
        message(FATAL_ERROR "Unexpected JSON report:\n${report}\nExpected:\n${EXPECTED_JSON}")
    endif()
    expect_file_content("${WORK_DIR}/input.stereotypes.xml" "${SAMPLE_OUTPUT}")
    expect_no_temporary_file("${WORK_DIR}")

    # Without -f, the report holds no free function
    run_stereocode(input.xml -d -n -)
    expect_exit(0)
    expect_json("${RUN_OUTPUT}" "[]" free_functions)
    expect_json("${RUN_OUTPUT}" A types 0 name)

    file(REMOVE "${WORK_DIR}/facts.json" "${WORK_DIR}/input.stereotypes.xml")
    run_stereocode(input.xml -f -d -n -)
    expect_exit(0)
    string(REPLACE "\"stereocode_version\": \"${version}\"" "\"stereocode_version\": \"<version>\"" report "${RUN_OUTPUT}")
    if(NOT report STREQUAL EXPECTED_JSON)
        message(FATAL_ERROR "Unexpected JSON report on standard output:\n${RUN_OUTPUT}")
    endif()
    file(GLOB files RELATIVE "${WORK_DIR}" "${WORK_DIR}/*")
    if(NOT files STREQUAL "input.xml")
        message(FATAL_ERROR "A JSON report on standard output left the files '${files}'")
    endif()

    foreach(arguments "-n;-;-o;-" "STANDARD_INPUT;input.xml;-n;-")
        run_stereocode(${arguments})
        expect_error()
        if(NOT RUN_ERROR MATCHES "Standard output takes the output archive or the JSON report" OR NOT RUN_OUTPUT STREQUAL "")
            message(FATAL_ERROR "Unexpected result of ${arguments}\nstdout: ${RUN_OUTPUT}\nstderr: ${RUN_ERROR}")
        endif()
    endforeach()

    run_stereocode(input.xml -d)
    expect_error()
    if(NOT RUN_ERROR MATCHES "--json-report \\(-n\\)")
        message(FATAL_ERROR "The error of -d alone does not name the JSON report: ${RUN_ERROR}")
    endif()

    run_stereocode(input.xml -d -n missing/facts.json)
    expect_error()
    if(NOT RUN_ERROR MATCHES "missing/facts.json")
        message(FATAL_ERROR "The error does not name the JSON report: ${RUN_ERROR}")
    endif()
endfunction()

# The JSON report gives the facts of the detailed CSV report as values: a list for each list, null for a missing fact, the place of each
# element in the input archive, and for a static method the type that holds it
function(check_json_facts)
    file(WRITE "${WORK_DIR}/input.xml" "${FACTS_INPUT}")

    run_stereocode(input.xml -f -d -n facts.json)
    expect_exit(0)
    file(READ "${WORK_DIR}/facts.json" report)

    expect_json("${report}" Point types 1 name)
    expect_json("${report}" 2 types 1 line)
    expect_json("${report}" "/*/*[2]" types 1 elements 0 xpath)
    expect_json("${report}" [=[[ "label", "log", "x" ]]=] types 1 data_members)
    expect_json("${report}" 3 types 1 method_count)

    # The constructor Point(int v) : x(v) {}
    expect_json("${report}" "Point(int)" types 1 methods 0 signature)
    expect_json("${report}" "" types 1 methods 0 return_type)
    expect_json("${report}" [=[[ "x" ]]=] types 1 methods 0 data_members_written)
    expect_json("${report}" ON types 1 methods 0 object_state_used)

    # void moveBy(Point& other) { x += other.getX(); other.x = x; log.write(x); }
    expect_json("${report}" moveBy types 1 methods 3 name)
    expect_json("${report}" [=[[ "void-accessor", "command", "collaborator" ]]=] types 1 methods 3 stereotypes)
    expect_json("${report}" 11 types 1 methods 3 line)
    expect_json("${report}" 1 types 1 methods 3 element unit)
    expect_json("${report}" "/*/*[2]/*[2]/*[2]/*[5]" types 1 methods 3 element xpath)
    expect_json("${report}" [=[[ "log", "x" ]]=] types 1 methods 3 data_members_used)
    expect_json("${report}" [=[[ "other" ]]=] types 1 methods 3 parameters_written)
    expect_json("${report}" [=[[ "log.write(_)" ]]=] types 1 methods 3 calls_on_data_members)
    expect_json("${report}" [=[[ "other.getX()" ]]=] types 1 methods 3 calls_to_other_code)
    expect_json("${report}" [=[[ "Logger" ]]=] types 1 methods 3 collaborator_types)
    expect_json("${report}" [=[[ "[[nodiscard]]" ]]=] types 1 methods 1 attributes)

    expect_json("${report}" [=[[ "Shape" ]]=] types 3 parents)
    expect_json("${report}" [=[[ "area()" ]]=] types 3 inherited_method_signatures)
    expect_json("${report}" Python types 5 language)
    expect_json("${report}" "add(Item,_)" types 5 methods 1 signature)
    expect_json("${report}" Balance.get types 6 methods 0 name)

    expect_json("${report}" origin free_functions 0 name)
    expect_json("${report}" Point free_functions 0 type)
    expect_json("${report}" [=[[ "Point(_)" ]]=] free_functions 0 calls_to_own_type)
    expect_json("${report}" Clock free_functions 1 type)
    expect_json("${report}" 2 free_functions 1 element unit)
    expect_json("${report}" [=[[ "java.util.ArrayList", "Clock" ]]=] free_functions 1 created_objects)
    expect_json("${report}" [=[[ "created-object", "expression" ]]=] free_functions 1 returns)
endfunction()

# A text of the code keeps its characters in the JSON report, where a quote, a backslash, and a line break are escaped and a parameter list
# of several lines stands on one line
#
# The C++ file:
#   void show(const char* text = "a \"quoted\" \\ word",
#             int width = 80) { }
function(check_json_text)
    set(INPUT [=[
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<unit xmlns="http://www.srcML.org/srcML/src" revision="1.0.0" language="C++" filename="show.cpp"><function><type><name>void</name></type> <name>show</name><parameter_list>(<parameter><decl><type><specifier>const</specifier> <name>char</name><modifier>*</modifier></type> <name>text</name> <init>= <expr><literal type="string">"a \"quoted\" \\ word"</literal></expr></init></decl></parameter>,
          <parameter><decl><type><name>int</name></type> <name>width</name> <init>= <expr><literal type="number">80</literal></expr></init></decl></parameter>)</parameter_list> <block>{<block_content> </block_content>}</block></function>
</unit>
]=])

    file(WRITE "${WORK_DIR}/input.xml" "${INPUT}")

    run_stereocode(input.xml -f -d -n facts.json)
    expect_exit(0)
    file(READ "${WORK_DIR}/facts.json" report)
    if(NOT report MATCHES [=["parameter_list": "\(const char\* text = \\"a \\\\\\"quoted\\\\\\" \\\\\\\\ word\\", int width = 80\)",]=])
        message(FATAL_ERROR "The JSON report does not escape the parameter list:\n${report}")
    endif()
    expect_json("${report}" [=[(const char* text = "a \"quoted\" \\ word", int width = 80)]=] free_functions 0 parameter_list)
endfunction()

run_check()
