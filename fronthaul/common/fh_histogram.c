/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "fh_histogram.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "log.h"

void fh_histogram_print(const char *name, fh_histogram_t *hist, uint32_t window_start, uint32_t window_end)
{
  if (hist->count == 0)
    return;
  char buf[4096];
  int len = snprintf(buf,
                     sizeof(buf),
                     "  %s (mean: %.2f symbols) window [%u, %u]:",
                     name,
                     (double)hist->sum / hist->count,
                     window_start,
                     window_end);
  bool first = true;
  for (int i = 0; i < FH_HISTOGRAM_SIZE; i++) {
    if (hist->hist[i] > 0) {
      int bucket = i - FH_HISTOGRAM_SIZE / 2;
      char bin_str[64];
      int bin_len = 0;
      if (i == 0) {
        bin_len = snprintf(bin_str, sizeof(bin_str), "%s<=%+d:%lu", first ? " " : ", ", bucket, hist->hist[i]);
      } else if (i == FH_HISTOGRAM_SIZE - 1) {
        bin_len = snprintf(bin_str, sizeof(bin_str), "%s>=%+d:%lu", first ? " " : ", ", bucket, hist->hist[i]);
      } else {
        bin_len = snprintf(bin_str, sizeof(bin_str), "%s%+d:%lu", first ? " " : ", ", bucket, hist->hist[i]);
      }
      first = false;
      if (len + bin_len < sizeof(buf)) {
        strcpy(buf + len, bin_str);
        len += bin_len;
      } else {
        break; // buffer full
      }
    }
  }
  LOG_I(HW, "%s\n", buf);
  memset(hist, 0, sizeof(*hist));
}
