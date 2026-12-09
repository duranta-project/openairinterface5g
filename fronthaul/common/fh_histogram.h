/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef FH_HISTOGRAM_H
#define FH_HISTOGRAM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Histogram of packet arrival times in symbols relative to the window they were expected in
#define FH_HISTOGRAM_SIZE 64

typedef struct {
  uint64_t hist[FH_HISTOGRAM_SIZE];
  int64_t sum;
  uint64_t count;
} fh_histogram_t;

// Counts diff, clamped to the outer bins
static inline void fh_histogram_count(fh_histogram_t *hist, int32_t diff)
{
  int bin = diff + FH_HISTOGRAM_SIZE / 2;
  bin = bin < 0 ? 0 : bin > FH_HISTOGRAM_SIZE - 1 ? FH_HISTOGRAM_SIZE - 1 : bin;
  hist->sum += diff;
  hist->count++;
  hist->hist[bin]++;
}

// Logs the non-empty bins with the accepted window, then clears the histogram. Nothing is logged
// when it is empty.
void fh_histogram_print(const char *name, fh_histogram_t *hist, uint32_t window_start, uint32_t window_end);

#ifdef __cplusplus
}
#endif

#endif /* FH_HISTOGRAM_H */
