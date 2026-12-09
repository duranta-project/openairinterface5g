# SPDX-License-Identifier: LicenseRef-CSSL-1.0

if (ENABLE_TESTS)
    # add_nr_fapi_test(<name> <codec> <labels>): build <name>_test.c against <codec>
    # and register it as ctest <name>_test with <labels>.
    function(add_nr_fapi_test name codec labels)
        add_executable(${name}_test ${name}_test.c)
        target_link_libraries(${name}_test PUBLIC ${codec})
        target_link_libraries(${name}_test PRIVATE pthread UTIL ${T_LIB} minimal_lib)
        add_dependencies(tests ${name}_test)
        add_test(${name}_test ${name}_test)
        set_tests_properties(${name}_test PROPERTIES LABELS "${labels}")
    endfunction()

    add_subdirectory(p5)
    add_subdirectory(p7)

    add_executable(nfapi_pull_push_test nfapi_pull_push_test.c)
    target_link_libraries(nfapi_pull_push_test PRIVATE nfapi_common pthread UTIL ${T_LIB} minimal_lib)
    add_dependencies(tests nfapi_pull_push_test)
    add_test(nfapi_pull_push_test nfapi_pull_push_test)
    set_tests_properties(nfapi_pull_push_test PROPERTIES LABELS "fapi")
endif ()
