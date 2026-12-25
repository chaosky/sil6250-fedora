// SPDX-License-Identifier: GPL-2.0-only
/*
 * Host-matching SIL6250 driver for libfprint 1.94.100.
 * The virtual discovery mechanism is only an opt-in for a fixed misc node.
 * The device interface accepts neither an arbitrary path nor a capture file.
 */
#include "fpi-device.h"
#include "fpi-print.h"
#include <sil6250_ffi.h>
#include <string.h>

#define SIL_DEVICE_PATH "/dev/sil6250"
#define SIL_MAX_RETRIES (SIL_STAGES * 4)
#define SIL_PRESS_TIMEOUT (60 * G_TIME_SPAN_SECOND)

struct _FpiDeviceSil6250
{
  FpDevice   parent;
  SilHandle *handle;
};

G_DECLARE_FINAL_TYPE (FpiDeviceSil6250, fpi_device_sil6250, FPI, DEVICE_SIL6250, FpDevice)
G_DEFINE_TYPE (FpiDeviceSil6250, fpi_device_sil6250, FP_TYPE_DEVICE)

static const FpIdEntry sil_ids[] = {
  { .virtual_envvar = "FP_SIL6250" },
  { .virtual_envvar = NULL }
};

static void
sil_probe_device (FpDevice *device)
{
  if (g_strcmp0 (fpi_device_get_virtual_env (device), SIL_DEVICE_PATH) != 0)
    {
      fpi_device_probe_complete (device, NULL, NULL,
                                 fpi_device_error_new (FP_DEVICE_ERROR_NOT_SUPPORTED));
      return;
    }

  fpi_device_probe_complete (device, "sil6250", NULL, NULL);
}

static void
open_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancel)
{
  SilHandle *handle = NULL;
  int status;

  if (g_task_return_error_if_cancelled (task))
    return;
  status = sil_open (&handle);
  if (status != SIL_OK || !handle)
    {
      if (handle)
        sil_close (handle);
      g_task_return_error (task, fpi_device_error_new_msg (FP_DEVICE_ERROR_GENERAL,
                                                          "SIL6250 open failed (%d)", status));
      return;
    }
  g_task_return_pointer (task, handle, (GDestroyNotify) sil_close);
}

static void
open_done (GObject *source, GAsyncResult *result, gpointer data)
{
  FpiDeviceSil6250 *self = FPI_DEVICE_SIL6250 (source);
  GError *error = NULL;

  self->handle = g_task_propagate_pointer (G_TASK (result), &error);
  fpi_device_open_complete (FP_DEVICE (source), error);
}

static void
sil_open_device (FpDevice *device)
{
  g_autoptr(GTask) task = g_task_new (device, fpi_device_get_cancellable (device),
                                     open_done, NULL);
  g_task_run_in_thread (task, open_thread);
}

static void
sil_close_device (FpDevice *device)
{
  FpiDeviceSil6250 *self = FPI_DEVICE_SIL6250 (device);

  g_clear_pointer (&self->handle, sil_close);
  fpi_device_close_complete (device, NULL);
}

/* One operation per device, one in-flight GTask per operation. GTask keeps
 * the device alive. Never release it early on cancellation: the worker may
 * still be using the handle. Only the main context touches libfprint objects.
 */
typedef struct
{
  SilHandle *handle;
  gboolean   enrolling;
  guint      completed;
  guint      retries;
  gint64     deadline;
  GPtrArray *templates; /* immutable GVariants, in libfprint gallery order */
  GVariant  *output;
  gint       match;
} SilOperation;

static void
op_free (SilOperation *op)
{
  g_clear_pointer (&op->templates, g_ptr_array_unref);
  g_clear_pointer (&op->output, g_variant_unref);
  g_free (op);
}

static int
export_template (SilOperation *op)
{
  g_autofree guint8 *buf = g_malloc (SIL_MAX_TEMPLATE);
  size_t used = 0;
  int rc = sil_export (op->handle, buf, SIL_MAX_TEMPLATE, &used);

  if (rc == SIL_OK && used && used <= SIL_MAX_TEMPLATE)
    op->output = g_variant_ref_sink (g_variant_new_fixed_array (G_VARIANT_TYPE_BYTE,
                                                                buf, used, 1));
  /* Discard the extra copy in the export allocation, even on failure. */
  explicit_bzero (buf, SIL_MAX_TEMPLATE);
  return op->output ? SIL_OK : SIL_INTERNAL;
}

static int
compare_templates (SilOperation *op, GCancellable *cancel)
{
  int best = SIL_MATCH_MIN - 1;

  for (guint i = 0; i < op->templates->len; i++)
    {
      GVariant *data = g_ptr_array_index (op->templates, i);
      gsize len;
      const guint8 *bytes = g_variant_get_fixed_array (data, &len, 1);
      int score = 0;
      int rc;

      if (g_cancellable_is_cancelled (cancel))
        return SIL_INTERNAL;
      rc = sil_compare (op->handle, bytes, len, &score);
      if (rc != SIL_OK)
        return rc;
      if (score > best)
        {
          best = score;
          op->match = (gint) i;
        }
    }
  return SIL_OK;
}

static void
capture_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancel)
{
  SilOperation *op = data;
  int rc;

  if (g_task_return_error_if_cancelled (task))
    return;
  if (op->completed == 0 && op->retries == 0)
    {
      rc = sil_reset (op->handle);
      if (rc != SIL_OK)
        {
          g_task_return_error (task, fpi_device_error_new (FP_DEVICE_ERROR_GENERAL));
          return;
        }
    }
  for (;;)
    {
      if (g_get_monotonic_time () >= op->deadline)
        {
          g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_TIMED_OUT,
                                   "SIL6250 press timed out");
          return;
        }
      rc = sil_capture (op->handle, op->enrolling);
      if (g_task_return_error_if_cancelled (task))
        return;
      if (rc != SIL_WAIT)
        break;
    }
  if (rc == SIL_RETRY)
    {
      g_task_return_int (task, SIL_RETRY);
      return;
    }
  if (rc == SIL_OK)
    {
      if (!op->enrolling)
        rc = compare_templates (op, cancel);
      else if (op->completed + 1 == SIL_STAGES)
        rc = export_template (op);
    }
  if (rc != SIL_OK)
    {
      g_task_return_error (task,
                           fpi_device_error_new_msg (rc == SIL_INVALID ?
                                                     FP_DEVICE_ERROR_DATA_INVALID :
                                                     FP_DEVICE_ERROR_GENERAL,
                                                     "SIL6250 operation failed (%d)", rc));
      return;
    }

  g_task_return_int (task, SIL_OK);
}

static void schedule_capture (FpDevice *device, SilOperation *op);

static void
capture_done (GObject *source, GAsyncResult *result, gpointer data)
{
  FpDevice *device = FP_DEVICE (source);
  SilOperation *op = data;
  GError *error = NULL;
  gssize rc = g_task_propagate_int (G_TASK (result), &error);

  /* A slow device or a late main-loop dispatch must never authorize a
   * result after its deadline. Clean up the Rust session before publishing. */
  if (!error && g_get_monotonic_time () >= op->deadline)
    error = g_error_new_literal (G_IO_ERROR, G_IO_ERROR_TIMED_OUT, "SIL6250 press timed out");

  if (error || !op->enrolling)
    {
      int status = sil_reset (op->handle);
      if (!error && status != SIL_OK)
        error = fpi_device_error_new (FP_DEVICE_ERROR_GENERAL);
    }

  if (error)
    {
      fpi_device_action_error (device, error);
    }
  else if (!op->enrolling)
    {
      GPtrArray *prints = NULL;
      FpPrint *match = NULL;

      fpi_device_get_identify_data (device, &prints);
      if (op->match >= 0)
        match = g_ptr_array_index (prints, op->match);
      if (rc == SIL_RETRY)
        error = fpi_device_retry_new (FP_DEVICE_RETRY_GENERAL);
      /* Never export the scan or a reusable probe. */
      fpi_device_identify_report (device, match, NULL, error);
      fpi_device_identify_complete (device, NULL);
    }
  else
    {
      if (rc == SIL_RETRY)
        {
          op->retries++;
          error = fpi_device_retry_new (FP_DEVICE_RETRY_GENERAL);
        }
      else
        {
          op->completed++;
          op->deadline = g_get_monotonic_time () + SIL_PRESS_TIMEOUT;
        }
      fpi_device_enroll_progress (device, op->completed, NULL, error);

      /* The progress callback itself can cancel the action. */
      if (!fpi_device_action_is_cancelled (device) &&
          op->completed < SIL_STAGES && op->retries < SIL_MAX_RETRIES)
        {
          schedule_capture (device, op);
          return;
        }

      int status = sil_reset (op->handle);
      if (fpi_device_action_is_cancelled (device))
        {
          fpi_device_enroll_complete (device, NULL,
                                      g_error_new_literal (G_IO_ERROR, G_IO_ERROR_CANCELLED,
                                                           "Enrollment cancelled"));
        }
      else if (status != SIL_OK || op->retries >= SIL_MAX_RETRIES)
        {
          fpi_device_enroll_complete (device, NULL,
                                      fpi_device_error_new (FP_DEVICE_ERROR_GENERAL));
        }
      else
        {
          FpPrint *print = NULL;
          fpi_device_get_enroll_data (device, &print);
          fpi_print_set_type (print, FPI_PRINT_RAW);
          fpi_print_set_device_stored (print, FALSE);
          g_object_set (print, "fpi-data", op->output, NULL);
          fpi_device_enroll_complete (device, g_object_ref (print), NULL);
        }
    }
  op_free (op);
}

static void
schedule_capture (FpDevice *device, SilOperation *op)
{
  g_autoptr(GTask) task = g_task_new (device, fpi_device_get_cancellable (device),
                                     capture_done, op);
  g_task_set_task_data (task, op, NULL);
  g_task_run_in_thread (task, capture_thread);
}

static void
sil_begin (FpDevice *device)
{
  SilOperation *op = g_new0 (SilOperation, 1);

  op->handle = FPI_DEVICE_SIL6250 (device)->handle;
  op->enrolling = fpi_device_get_current_action (device) == FPI_DEVICE_ACTION_ENROLL;
  op->deadline = g_get_monotonic_time () + SIL_PRESS_TIMEOUT;
  op->match = -1;

  if (!op->enrolling)
    {
      GPtrArray *prints = NULL;

      fpi_device_get_identify_data (device, &prints);
      op->templates = g_ptr_array_new_with_free_func ((GDestroyNotify) g_variant_unref);
      for (guint i = 0; i < prints->len; i++)
        {
          FpPrint *print = g_ptr_array_index (prints, i);
          g_autoptr(GVariant) data = NULL;

          if (fp_print_compatible (print, device) && fpi_print_get_type (print) == FPI_PRINT_RAW)
            g_object_get (print, "fpi-data", &data, NULL);
          if (!data || !g_variant_is_of_type (data, G_VARIANT_TYPE_BYTESTRING) ||
              g_variant_get_size (data) == 0 || g_variant_get_size (data) > SIL_MAX_TEMPLATE)
            {
              op_free (op);
              fpi_device_identify_complete (device, fpi_device_error_new (FP_DEVICE_ERROR_DATA_INVALID));
              return;
            }
          g_ptr_array_add (op->templates, g_steal_pointer (&data));
        }
    }

  fpi_device_report_finger_status (device, FP_FINGER_STATUS_NEEDED);
  schedule_capture (device, op);
}

static void
sil_finalize (GObject *object)
{
  FpiDeviceSil6250 *self = FPI_DEVICE_SIL6250 (object);

  g_clear_pointer (&self->handle, sil_close);
  G_OBJECT_CLASS (fpi_device_sil6250_parent_class)->finalize (object);
}

static void
fpi_device_sil6250_init (FpiDeviceSil6250 *self)
{
}

static void
fpi_device_sil6250_class_init (FpiDeviceSil6250Class *klass)
{
  FpDeviceClass *device = FP_DEVICE_CLASS (klass);

  G_OBJECT_CLASS (klass)->finalize = sil_finalize;
  device->id = "sil6250";
  device->full_name = "Silead SIL6250";
  device->type = FP_DEVICE_TYPE_VIRTUAL;
  device->id_table = sil_ids;
  device->scan_type = FP_SCAN_TYPE_PRESS;
  device->nr_enroll_stages = SIL_STAGES;
  device->temp_hot_seconds = -1;
  device->probe = sil_probe_device;
  device->open = sil_open_device;
  device->close = sil_close_device;
  device->enroll = sil_begin;
  /* libfprint 1.94.100 implements verify via a one-print identification. */
  device->identify = sil_begin;
  fpi_device_class_auto_initialize_features (device);
}
