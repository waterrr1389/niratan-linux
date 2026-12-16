# SPDX-License-Identifier: GPL-3.0-or-later
#
# Fails when the function groups given to niratan_add_grouped_test do not list
# every test function of the executable exactly once, so a function added to
# the source but to no group cannot silently stop running.
#
#   cmake -DTEST=<executable> -DFUNCTIONS=<comma separated> -P check_test_groups.cmake

execute_process(COMMAND "${TEST}" -functions
    OUTPUT_VARIABLE output RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${TEST} -functions failed (${result})")
endif()
string(REPLACE "()" "" output "${output}")
string(REGEX REPLACE "[\r\n]+" ";" declared "${output}")
list(FILTER declared EXCLUDE REGEX "^$")
string(REPLACE "," ";" grouped "${FUNCTIONS}")

set(problems)
foreach(function IN LISTS declared)
    list(FIND grouped "${function}" at)
    if(at EQUAL -1)
        list(APPEND problems "in no group: ${function}")
    endif()
endforeach()
set(seen)
foreach(function IN LISTS grouped)
    list(FIND declared "${function}" at)
    if(at EQUAL -1)
        list(APPEND problems "not a test function: ${function}")
    endif()
    list(FIND seen "${function}" again)
    if(NOT again EQUAL -1)
        list(APPEND problems "in two groups: ${function}")
    endif()
    list(APPEND seen "${function}")
endforeach()
if(problems)
    list(JOIN problems "\n  " text)
    message(FATAL_ERROR "Test groups of ${TEST} do not match its functions:\n  ${text}")
endif()
