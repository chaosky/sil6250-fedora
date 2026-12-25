// SPDX-License-Identifier: GPL-2.0-only
// Standalone lab client. Never contacts fprintd, enrolls a system user or
// serializes prints. stdout is a deliberately closed set of CSV fields.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <glib-unix.h>
#include <fprint.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#define NODE "/dev/sil6250"
#define DRIVER "sil6250"

typedef struct {
    GCancellable *cancel;
    guint timer, interrupt;
    gint64 start;
    gboolean expired, interrupted;
} Action;

static void
event(const char *phase, int index, int total, const char *result,
      const Action *a, const GError *err)
{
    const char *reason = "none";
    if (a && a->interrupted) reason = "interrupt";
    else if (a && a->expired) reason = "timeout";
    else if (err && err->domain == FP_DEVICE_RETRY) reason = "retry";
    else if (err && err->domain == FP_DEVICE_ERROR) reason = "device";
    else if (g_error_matches(err, G_IO_ERROR, G_IO_ERROR_TIMED_OUT)) reason = "timeout";
    else if (err && err->domain == G_IO_ERROR) reason = "io";
    else if (err) reason = "other";
    gint64 ms = a ? (g_get_monotonic_time() - a->start) / 1000 : 0;
    printf("%s,%d,%d,%s,%" G_GINT64_FORMAT ",%s,%d\n",
           phase, index, total, result, ms, reason, err ? err->code : 0);
    fflush(stdout);
    if (err || (a && (a->interrupted || a->expired)))
        g_printerr("  %s (%s %d)\n", phase, reason, err ? err->code : 0);
}

static gboolean
timeout_cb(gpointer data)
{
    Action *a = data;
    a->timer = 0;
    a->expired = TRUE;
    g_cancellable_cancel(a->cancel);
    return G_SOURCE_REMOVE;
}

static gboolean
interrupt_cb(gpointer data)
{
    Action *a = data;
    a->interrupt = 0;
    a->interrupted = TRUE;
    g_cancellable_cancel(a->cancel);
    return G_SOURCE_REMOVE;
}

// libfprint's sync API dispatches the default GLib context while awaiting I/O.
// Cancellation is cooperative, not a forced termination of in-flight work.
static void
begin(Action *a, guint seconds)
{
    *a = (Action){ .cancel = g_cancellable_new(), .start = g_get_monotonic_time() };
    a->timer = g_timeout_add(seconds * 1000, timeout_cb, a);
    a->interrupt = g_unix_signal_add(SIGINT, interrupt_cb, a);
}

static gboolean
finished(Action *a, gboolean ok)
{
    if (a->interrupt) g_source_remove(a->interrupt);
    if (a->timer) g_source_remove(a->timer);
    g_clear_object(&a->cancel);
    return ok && !a->expired && !a->interrupted;
}

static void
progress(FpDevice *dev, gint count, FpPrint *partial G_GNUC_UNUSED,
         gpointer data, GError *error)
{
    int total = fp_device_get_nr_enroll_stages(dev);
    event("stage", count, total, error ? "retry" : "ok", data, error);
    g_printerr("录入 %d/%d。%s请抬起手指%s\n", count, total,
               error ? "本次未采纳。" : "", count < total ? "，停一秒后稍换位置再轻触。" : "。");
}

static int
verify_group(FpDevice *dev, FpPrint *print, int trials, gboolean same)
{
    const char *phase = same ? "same" : "different";
    int mismatches = 0, decisions = 0;
    for (int i = 1; i <= trials; i++) {
        g_printerr("\n%d/%d  %s。请先抬手，再按回车；回车后等一秒再轻触。\n", i, trials,
                   same ? "使用刚录入的右手食指" : "改用未录入的右手中指");
        int ch;
        do { ch = getchar(); } while (ch != '\n' && ch != EOF);
        if (ch == EOF) {
            event(phase, i, trials, "aborted", NULL, NULL);
            return -1;
        }
        g_printerr("请等一秒再轻触传感器。如无响应，请抬起后重试。\n");
        g_autoptr(GError) err = NULL;
        gboolean match = FALSE;
        Action a;
        begin(&a, 25);
        gboolean ok = fp_device_verify_sync(dev, print, a.cancel, NULL, NULL,
                                             &match, NULL, &err);
        if (!finished(&a, ok)) {
            gboolean retry = err && err->domain == FP_DEVICE_RETRY &&
                             !a.expired && !a.interrupted;
            event(phase, i, trials, retry ? "retry" : "error", &a, err);
            if (retry) {
                g_printerr("采集失败，单独计数。\n");
                continue;
            }
            return -1;
        }
        event(phase, i, trials, match ? "match" : "reject", &a, NULL);
        g_printerr("%s%s\n", match ? "匹配。" : "未匹配。",
                   (!same && match) ? " 警告，出现非预期匹配，请核对所用手指。" : "");
        decisions++;
        mismatches += match != same;
    }
    return decisions ? mismatches : -1;
}

static int
run_trials(FpDevice *dev, int trials)
{
    g_autoptr(GError) err = NULL;
    Action a;
    g_printerr("录入仅在内存中进行，Ctrl+C 可取消。请用右手食指轻触传感器，勿按下电源键。\n");
    begin(&a, 180);
    g_autoptr(FpPrint) print = fp_device_enroll_sync(dev, fp_print_new(dev), a.cancel,
                                                    progress, &a, &err);
    gboolean ok = finished(&a, print != NULL);
    event("enroll", 1, 1, ok ? "ok" : "error", &a, err);
    if (!ok) return 1;
    if (verify_group(dev, print, trials, TRUE) < 0) return 1;
    int unexpected = verify_group(dev, print, trials, FALSE);
    if (unexpected < 0) return 1;
    return unexpected ? 3 : 0;
}

static const char *
node_status(gboolean need_access)
{
    struct stat st;
    if (lstat(NODE, &st)) return "missing";
    if (!S_ISCHR(st.st_mode) || st.st_uid != 0 || st.st_gid != 0 || (st.st_mode & 07777) != 0600)
        return "unsafe_node";
    g_autofree char *expected = g_strdup_printf("%u:%u\n", major(st.st_rdev), minor(st.st_rdev));
    g_autofree char *actual = NULL;
    if (!g_file_get_contents("/sys/class/misc/sil6250/dev", &actual, NULL, NULL)
        || g_strcmp0(expected, actual)) return "wrong_node";
    if (access(NODE, R_OK | W_OK)) {
        if (need_access) return "denied";
        g_printerr("节点符合 root:root 0600，当前为只读预检；打开设备需要管理员权限。\n");
    }
    return "ok";
}

int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    gboolean probe = FALSE, open_only = FALSE, run = FALSE;
    int trials = 30;
    GOptionEntry entries[] = {
        {"probe", 0, 0, G_OPTION_ARG_NONE, &probe, "预检设备和驱动（默认）", NULL},
        {"open", 0, 0, G_OPTION_ARG_NONE, &open_only, "只打开再关闭设备", NULL},
        {"run", 0, 0, G_OPTION_ARG_NONE, &run, "交互式录入和验证，CSV 输出到 stdout", NULL},
        {"trials", 0, 0, G_OPTION_ARG_INT, &trials, "每组验证次数，默认 30", "N"},
        {NULL}
    };
    g_autoptr(GOptionContext) opts = g_option_context_new("— 独立 SIL6250 物理测试");
    g_option_context_add_main_entries(opts, entries, NULL);
    if (!g_option_context_parse(opts, &argc, &argv, NULL) || argc != 1 ||
        probe + open_only + run > 1 || trials < 1 || trials > 1000) {
        g_printerr("参数错误，请查看 --help。\n");
        return 2;
    }
    if (run && !isatty(STDIN_FILENO)) {
        g_printerr("--run 需要交互式终端。\n");
        return 2;
    }
    struct rlimit lim = {0, 0};
    if (setrlimit(RLIMIT_CORE, &lim)) return 1;
    g_setenv("FP_DRIVERS_ALLOWLIST", DRIVER, TRUE);
    g_setenv("FP_SIL6250", NODE, TRUE);
    g_setenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/dev/null", TRUE);
    g_setenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/dev/null", TRUE);
    g_unsetenv("FP_DEVICE_EMULATION");
    g_unsetenv("G_MESSAGES_DEBUG");
    Dl_info info;
    if (dladdr((void *)fp_context_new, &info))
        g_printerr("libfprint 位置 %s\n", info.dli_fname);
    puts("phase,index,total,result,elapsed_ms,reason,code");
    const char *status = node_status(open_only || run);
    event("node", 1, 1, status, NULL, NULL);
    if (!g_str_equal(status, "ok")) {
        g_printerr(NODE " 无法使用 (%s)。检查模块、设备权限和运行身份，保留 root 专用权限。\n", status);
        return 2;
    }
    g_autoptr(FpContext) ctx = fp_context_new();
    GPtrArray *devices = fp_context_get_devices(ctx);
    FpDevice *dev = devices->len == 1 ? g_ptr_array_index(devices, 0) : NULL;
    if (!dev || g_strcmp0(fp_device_get_driver(dev), DRIVER) ||
        fp_device_has_feature(dev, FP_DEVICE_FEATURE_STORAGE) ||
        !fp_device_has_feature(dev, FP_DEVICE_FEATURE_VERIFY)) {
        event("driver", 1, 1, "unavailable", NULL, NULL);
        g_printerr("无法确认唯一的 SIL6250 主机验证驱动，请检查隔离测试包。\n");
        return 2;
    }
    event("driver", 1, 1, "ok", NULL, NULL);
    g_printerr("已发现 SIL6250，录入要求 %d 次。\n", fp_device_get_nr_enroll_stages(dev));
    if (!open_only && !run) return 0;

    Action a;
    g_autoptr(GError) err = NULL;
    begin(&a, 15);
    gboolean ok = fp_device_open_sync(dev, a.cancel, &err);
    ok = finished(&a, ok);
    event("open", 1, 1, ok ? "ok" : "error", &a, err);
    if (!fp_device_is_open(dev)) return 1;
    int result = !ok ? 1 : run ? run_trials(dev, trials) : 0;
    g_clear_error(&err);
    begin(&a, 15);
    ok = fp_device_close_sync(dev, a.cancel, &err);
    ok = finished(&a, ok);
    event("close", 1, 1, ok ? "ok" : "error", &a, err);
    return ok ? result : 1;
}
