# SPDX-License-Identifier: LicenseRef-CSSL-1.0

if(ENABLE_TESTS)
  add_executable(sdap_test sdap_test.c nr_sdap/nr_sdap_qos_rule.c)
  target_link_libraries(sdap_test PRIVATE asn1_nr_rrc_hdrs ds alg UTIL)
  add_dependencies(tests sdap_test)
  add_test(NAME sdap_test COMMAND sdap_test)
endif()
