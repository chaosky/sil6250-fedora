#!/usr/bin/bash
# SPDX-License-Identifier: MIT
# Private, per-session measurement. Only the installed device client needs root.
set -euo pipefail
umask 077
export PATH=/usr/bin:/usr/sbin
export LC_ALL=C.UTF-8
unset LD_PRELOAD LD_LIBRARY_PATH LD_AUDIT PYTHONPATH PYTHONHOME G_MESSAGES_DEBUG
[[ $EUID != 0 ]] || { echo '请以普通用户运行采集脚本。' >&2; exit 2; }
mode=${1:---probe}
case "$mode:$#" in
    --probe:0|--probe:1|--open:1|--run:1) args=("$mode");;
    --run:3)
        [[ $2 == --trials && $3 =~ ^([1-9][0-9]{0,2}|1000)$ ]] ||
            { echo '每组次数为 1 到 1000 的整数。' >&2; exit 2; }
        args=(--run --trials "$3");;
    *) echo "用法：$0 --probe | --open | --run [--trials N]" >&2; exit 2;;
esac
cd "$(dirname "$0")/.."
if [[ ! -e results ]]; then mkdir -m700 results; fi
[[ -d results && ! -L results && -O results && $(stat -c %a results) == 700 ]] ||
    { echo '请核对 results 目录的所有权和权限（要求本人所有，0700）。' >&2; exit 2; }
dest=$(mktemp -d "results/$(date -u +%Y%m%dT%H%M%SZ)-XXXXXXXX")
echo "本次记录保存在 $dest" >&2
prefix=/usr/libexec/sil6250-test
cli=$prefix/sil6250-check
report=$prefix/report.py

not_ready() {
    printf '%s\n' "$1" | tee "$dest/report.txt" >&2
    echo 'precheck_exit=2' >>"$dest/environment.txt"
    exit 2
}

{
    echo "mode=$mode"
    echo "kernel=$(uname -r)"
    for name in sil6250-test sil6250-dkms libfprint fprintd; do
        printf '%s=' "$name"
        rpm -q --qf '%{EVR}.%{ARCH}\n' "$name" 2>/dev/null || :
    done
    if [[ -d /sys/module/sil6250 ]]; then echo 'loaded=yes'; else echo 'loaded=no'; fi
    version=$(modinfo -F version sil6250 2>/dev/null || :)
    echo "module_version=${version:-unavailable}"
    if [[ -c /dev/sil6250 ]]; then
        stat -c 'node=%a uid=%u gid=%g' /dev/sil6250
    else
        echo 'node=missing'
    fi
    sb=$(mokutil --sb-state 2>/dev/null | head -1 || :)
    case "$sb" in
        'SecureBoot enabled'|'SecureBoot disabled') echo "$sb";;
        *) echo 'SecureBoot unknown';;
    esac
} > "$dest/environment.txt"
cat "$dest/environment.txt" >&2

rpm -q --quiet sil6250-test || not_ready '未安装 sil6250-test，未调用设备程序。'
for file in "$cli" "$prefix/libfprint-2.so.2" "$report"; do
    [[ -f $file && ! -L $file && $(rpm -qf --qf '%{NAME}' "$file") == sil6250-test ]] ||
        not_ready '测试程序或库不属于隔离测试包，已停止。'
done
rpm -V --noscripts sil6250-test >/dev/null ||
    not_ready '测试包文件校验失败，已停止。'
echo 'rpm_verify=ok' >> "$dest/environment.txt"

cmd=("$cli")
if [[ $mode != --probe ]]; then
    [[ -c /dev/sil6250 ]] || not_ready '尚未检测到设备节点，未请求管理员权限。'
    if [[ $mode == --run && ! -t 0 ]]; then not_ready '交互测试需在终端执行。'; fi
    cmd=(/usr/bin/sudo -- "$cli")
fi
status=0
"${cmd[@]}" "${args[@]}" >"$dest/events.csv" || status=$?
echo "client_exit=$status" >>"$dest/environment.txt"
if [[ -s $dest/events.csv ]]; then
    if ! /usr/bin/python3 -I "$report" "$dest/events.csv" >"$dest/report.txt"; then
        echo '报告解析失败。请检查 CSV 是否完整。' > "$dest/report.txt"
    fi
else
    echo '未收到事件。请确认设备程序是否已启动。' >"$dest/report.txt"
fi
cat "$dest/report.txt"
exit "$status"
