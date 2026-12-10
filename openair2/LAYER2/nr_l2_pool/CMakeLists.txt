# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_library(nr_l2_pool STATIC nr_l2_pool.c)
target_link_libraries(nr_l2_pool PUBLIC pktbuf PRIVATE log_headers)
