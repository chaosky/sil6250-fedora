// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stddef.h>
#include <stdint.h>

/* One handle per open device. All calls must be serialized by the caller.
 * A capture polls for one finger. Only SIL_OK permits consuming the output.
 * Keep the same handle for all stages. No image/secret leaves this API. */
typedef struct SilHandle SilHandle;
#define SIL_STAGES 15
#define SIL_MAX_TEMPLATE (2u * 1024u * 1024u)
enum { SIL_OK=0, SIL_WAIT=1, SIL_RETRY=2, SIL_INVALID=-1, SIL_IO=-2, SIL_INTERNAL=-3 };
int sil_open(SilHandle **out);
void sil_close(SilHandle *dev);
/* Clear pending enrollment and probe. Call once per new operation. */
int sil_reset(SilHandle *dev);
/* Poll one sample (<=500 ms finger poll, excluding transport delays).
 * enrolling=1: append a valid stage, requiring a lift between presses.
 * enrolling=0: remember one probe for subsequent sil_compare calls. */
int sil_capture(SilHandle *dev, int enrolling);
/* Only valid after SIL_STAGES successful enrollment captures. */
int sil_export(SilHandle *dev, uint8_t *out, size_t capacity, size_t *used);
/* Compare latest probe with one multi-stage template, return inlier count. */
int sil_compare(SilHandle *dev, const uint8_t *data, size_t len, int *score);
#define SIL_MATCH_MIN 5
