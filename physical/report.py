#!/usr/bin/python3
# SPDX-License-Identifier: MIT
"""Summarize one sil6250-check session without handling fingerprint material."""
import argparse
import csv
import math
import statistics
import sys
from collections import Counter

HEADER = "phase,index,total,result,elapsed_ms,reason,code".split(",")
GROUPS = ("same", "different")
DECISIONS = ("match", "reject")
VALID = {
    "node": {"ok", "missing", "denied", "unsafe_node", "wrong_node"},
    "driver": {"ok", "unavailable"},
    "open": {"ok", "error"}, "close": {"ok", "error"},
    "stage": {"ok", "retry"}, "enroll": {"ok", "error"},
    **{group: {*DECISIONS, "retry", "error", "aborted"} for group in GROUPS},
}


def parse(stream):
    rows = csv.reader(stream, strict=True)
    if next(rows, None) != HEADER:
        raise ValueError("CSV 表头不符")
    sessions = {phase: [] for phase in VALID}
    for line, fields in enumerate(rows, 2):
        if len(fields) != len(HEADER):
            raise ValueError(f"第 {line} 行字段数异常")
        phase, index, total, result, ms, reason, code = fields
        if result not in VALID.get(phase, ()) or reason not in (
            "none", "device", "retry", "timeout", "interrupt", "io", "other"
        ):
            raise ValueError(f"第 {line} 行状态异常")
        idx, count, elapsed, num = map(int, (index, total, ms, code))
        if not 0 <= idx <= count <= 1000 or count == 0 or elapsed < 0:
            raise ValueError(f"第 {line} 行数值无效")
        group = sessions[phase]
        if phase != "stage" and (idx != len(group) + 1 or (group and count != group[0][1])):
            raise ValueError("记录重复、乱序或不连续，请一次分析一份原始 CSV")
        group.append((idx, count, result, elapsed, reason, num))
    if not sessions["node"]:
        raise ValueError("没有预检记录")
    return sessions


def summarize(stream):
    data = parse(stream)
    lines = []
    for phase in ("node", "driver", "open", "enroll", "close"):
        for _, _, result, ms, reason, code in data[phase]:
            suffix = "" if reason == "none" else f" ({reason} {code})"
            lines.append(f"{phase}  {result}  {ms} ms{suffix}")
    if data["stage"]:
        good = sum(row[2] == "ok" for row in data["stage"])
        lines.append(f"录入进度  {good}/{data['stage'][0][1]}  重试 {len(data['stage']) - good}")
    if not (data["enroll"] or data["stage"]):
        return "\n".join(lines + ["尚无录入和验证结果。"])
    complete = all(data[k] and data[k][0][2] == "ok" for k in
                   ("node", "driver", "open", "enroll", "close"))
    for key, label, mistake in (("same", "同指拒识 FRR", "reject"),
                                ("different", "异指误接受 FAR", "match")):
        rows = data[key]
        counts = Counter(row[2] for row in rows)
        times = sorted(row[3] for row in rows if row[2] in DECISIONS)
        n = len(times)
        total = rows[0][1] if rows else 0
        complete &= n > 0 and len(rows) == total and not (counts["error"] or counts["aborted"])
        rate = f"{counts[mistake]}/{n} ({counts[mistake]/n:.1%})" if n else "无有效判断"
        lines.append(f"{label}  {rate}  重试 {counts['retry']}  错误 {counts['error']}  中断 {counts['aborted']}")
        if times:
            lines.append(f"  调用耗时（含等待按压）中位数 {statistics.median(times):g} ms，P95 {times[math.ceil(n*.95)-1]} ms")
        for i, _, result, _, reason, code in rows:
            if result in ("error", "aborted"):
                lines.append(f"  第 {i} 次 {result} ({reason} {code})")
        if key == "different" and counts[mistake]:
            lines.append("  警告，发现非预期匹配。请核对手指和测试流程，暂停用于认证。")
    if not complete:
        lines.append("测试未完成或有效判断不足。")
    lines.append("仅统计本次有明确判断的尝试。样本量有限，不能据此证明登录安全。")
    return "\n".join(lines)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", nargs="?", type=argparse.FileType("r", encoding="utf-8"), default=sys.stdin)
    try:
        print(summarize(parser.parse_args().csv))
    except (ValueError, OSError, csv.Error) as exc:
        parser.exit(2, f"无法解析测试记录，{exc}\n")
