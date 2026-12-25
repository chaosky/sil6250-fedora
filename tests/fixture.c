// SPDX-License-Identifier: GPL-2.0-only
/* Only linked into the isolated test library. Exercises state transitions,
 * not biometric matching. Refuse to run with privileges or in a service. */
#include "sil6250_ffi.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <glib.h>

struct SilHandle { unsigned steps; unsigned calls; int probe; };

static gboolean mode(const char *s) {
    return g_strcmp0(g_getenv("SIL_FIXTURE_CASE"), s)==0;
}
int sil_open(SilHandle **out) {
    if (!getuid() || !geteuid() || !mode("start") ||
        g_strcmp0(g_getenv("DBUS_SYSTEM_BUS_ADDRESS"), "unix:path=/dev/null"))
        return SIL_IO;
    *out = g_new0(SilHandle,1);
    return SIL_OK;
}
void sil_close(SilHandle *dev) {g_free(dev);}
int sil_reset(SilHandle *dev) {
    *dev=(SilHandle){0}; return SIL_OK;
}
int sil_capture(SilHandle *dev, int enrolling) {
    dev->calls++;
    if (mode("io")) return SIL_IO;
    if (mode("wait")) {g_usleep(15000);return SIL_WAIT;}
    if (dev->calls==1) return SIL_WAIT;
    if (mode("retry") && dev->calls==2) return SIL_RETRY;
    if (enrolling) dev->steps++; else dev->probe=1;
    return SIL_OK;
}
int sil_export(SilHandle *dev,uint8_t *out,size_t capacity,size_t *used) {
    if (dev->steps != SIL_STAGES || capacity < 2) return SIL_INVALID;
    out[0]='T'; out[1]=mode("second")?2:1; *used=2; return SIL_OK;
}
int sil_compare(SilHandle *dev,const uint8_t *data,size_t len,int *score) {
    if (!dev->probe || len!=2 || data[0]!='T' || mode("invalid")) return SIL_INVALID;
    *score=(data[1]==(mode("second")?2:1))?SIL_MATCH_MIN:SIL_MATCH_MIN-1;
    return SIL_OK;
}
