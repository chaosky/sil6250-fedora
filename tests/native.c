// SPDX-License-Identifier: GPL-2.0-only
/* Public API tests for the isolated libfprint linked with tests/fixture.c.
 * No D-Bus calls or persistent template files. Fixture modes change only
 * between synchronous requests, after all callbacks of that request return. */
#include <fprint.h>
#include <glib.h>
#include <stdlib.h>
#include <unistd.h>

typedef struct {
    int completed, retries;
    GCancellable *cancel;
} Progress;

static void
mode(const char *name)
{
    g_assert_cmpint(setenv("SIL_FIXTURE_CASE", name, 1), ==, 0);
}

static void
progress(FpDevice *dev, int completed, FpPrint *scan, gpointer data, GError *err)
{
    Progress *p = data;
    g_assert_null(scan);
    g_assert_true(g_main_context_is_owner(g_main_context_default()));
    if (err) {
        g_assert_error(err, FP_DEVICE_RETRY, FP_DEVICE_RETRY_GENERAL);
        p->retries++;
    } else {
        p->completed++;
    }
    g_assert_cmpint(completed, ==, p->completed);
    if (p->cancel && completed == 3)
        g_cancellable_cancel(p->cancel);
}

static FpPrint *
enroll(FpDevice *dev, const char *fixture, FpFinger finger, int retries)
{
    Progress state = {0};
    g_autoptr(GError) err = NULL;
    FpPrint *p = fp_print_new(dev);
    fp_print_set_finger(p, finger);
    mode(fixture);
    g_autoptr(FpPrint) enrolled = fp_device_enroll_sync(dev, p, NULL, progress, &state, &err);
    g_assert_no_error(err);
    g_assert_nonnull(enrolled);
    g_assert_cmpint(state.completed, ==, 15);
    g_assert_cmpint(state.retries, ==, retries);
    g_assert_false(fp_print_get_device_stored(enrolled));
    g_assert_null(fp_print_get_image(enrolled));
    g_autofree guchar *data = NULL;
    gsize n = 0;
    g_assert_true(fp_print_serialize(enrolled, &data, &n, &err));
    g_assert_no_error(err);
    FpPrint *copy = fp_print_deserialize(data, n, &err);
    g_assert_no_error(err);
    g_assert_true(fp_print_equal(enrolled, copy));
    g_assert_true(fp_print_compatible(copy, dev));
    g_assert_cmpint(fp_print_get_finger(copy), ==, finger);
    g_print("PASS 15-stage enroll + FpPrint round trip (%d retries)\n", retries);
    return copy;
}

static void
test_cancel_enroll(FpDevice *dev)
{
    g_autoptr(GError) err = NULL;
    g_autoptr(GCancellable) cancel = g_cancellable_new();
    Progress state = {.cancel=cancel};
    mode("start");
    FpPrint *p = fp_device_enroll_sync(dev, fp_print_new(dev), cancel, progress, &state, &err);
    g_assert_null(p);
    g_assert_error(err, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    g_assert_cmpint(state.completed, ==, 3);
    g_print("PASS cancellation from enrollment progress callback\n");
}

static void
verify(FpDevice *dev, FpPrint *p, const char *fixture, gboolean expected)
{
    mode(fixture);
    g_autoptr(GError) err = NULL;
    gboolean match = !expected;
    gboolean ok = fp_device_verify_sync(dev, p, NULL, NULL, NULL, &match, NULL, &err);
    g_assert_no_error(err);
    g_assert_true(ok);
    g_assert_cmpint(match, ==, expected);
    g_print("PASS verify expected=%d\n", expected);
}

static gboolean
cancel_wait(gpointer data)
{
    g_cancellable_cancel(data);
    return G_SOURCE_REMOVE;
}

static void
verify_error(FpDevice *dev, FpPrint *p, const char *fixture, GQuark domain, int code)
{
    mode(fixture);
    g_autoptr(GError) err = NULL;
    g_autoptr(GCancellable) cancel = g_cancellable_new();
    gboolean match = FALSE;
    if (g_str_equal(fixture, "wait"))
        g_timeout_add(50, cancel_wait, cancel);
    gboolean ok = fp_device_verify_sync(dev, p, cancel, NULL, NULL, &match, NULL, &err);
    g_assert_false(ok);
    g_assert_false(match);
    g_assert_error(err, domain, code);
    g_print("PASS verify failure case=%s\n", fixture);
}

static void
identify(FpDevice *dev, FpPrint *a, FpPrint *b)
{
    g_autoptr(GPtrArray) gallery = g_ptr_array_new();
    g_ptr_array_add(gallery, a);
    g_ptr_array_add(gallery, b);
    g_autoptr(FpPrint) match = NULL;
    g_autoptr(GError) err = NULL;
    mode("second");
    gboolean ok = fp_device_identify_sync(dev, gallery, NULL, NULL, NULL, &match, NULL, &err);
    g_assert_no_error(err);
    g_assert_true(ok);
    g_assert_true(match == b);
    g_print("PASS 1:N identified correct second print\n");
}

int main(void)
{
    g_assert_cmpint(geteuid(), !=, 0);
    g_assert_cmpstr(g_getenv("DBUS_SYSTEM_BUS_ADDRESS"), ==, "unix:path=/dev/null");
    g_assert_cmpstr(g_getenv("FP_DRIVERS_ALLOWLIST"), ==, "sil6250");
    g_autoptr(FpContext) ctx = fp_context_new();
    GPtrArray *devs = fp_context_get_devices(ctx);
    g_assert_cmpuint(devs->len, ==, 1);
    FpDevice *dev = g_ptr_array_index(devs, 0);
    g_assert_cmpstr(fp_device_get_driver(dev), ==, "sil6250");
    g_assert_cmpint(fp_device_get_nr_enroll_stages(dev), ==, 15);
    g_assert_true((fp_device_get_features(dev) & FP_DEVICE_FEATURE_IDENTIFY) != 0);
    g_assert_true((fp_device_get_features(dev) & FP_DEVICE_FEATURE_STORAGE) == 0);
    g_autoptr(GError) err = NULL;
    mode("start");
    g_assert_true(fp_device_open_sync(dev, NULL, &err));
    g_assert_no_error(err);
    g_print("PASS discovery + open\n");
    test_cancel_enroll(dev);
    g_autoptr(FpPrint) a = enroll(dev, "retry", FP_FINGER_RIGHT_INDEX, 1);
    g_autoptr(FpPrint) b = enroll(dev, "second", FP_FINGER_LEFT_INDEX, 0);
    verify(dev, a, "start", TRUE);
    verify(dev, a, "second", FALSE);
    identify(dev, a, b);
    verify_error(dev, a, "retry", FP_DEVICE_RETRY, FP_DEVICE_RETRY_GENERAL);
    verify_error(dev, a, "invalid", FP_DEVICE_ERROR, FP_DEVICE_ERROR_DATA_INVALID);
    verify_error(dev, a, "io", FP_DEVICE_ERROR, FP_DEVICE_ERROR_GENERAL);
    verify_error(dev, a, "wait", G_IO_ERROR, G_IO_ERROR_CANCELLED);
    verify(dev, b, "second", TRUE);
    g_assert_true(fp_device_close_sync(dev, NULL, &err));
    g_assert_no_error(err);
    g_assert_false(fp_device_is_open(dev));
    g_print("PASS close\n");
    return 0;
}
