# SPDX-License-Identifier: MIT
import io
import unittest

from report import summarize

HEADER = "phase,index,total,result,elapsed_ms,reason,code\n"
BASE = HEADER + """node,1,1,ok,0,none,0
driver,1,1,ok,0,none,0
open,1,1,ok,8,none,0
stage,0,1,retry,3,retry,1
stage,1,1,ok,300,none,0
enroll,1,1,ok,400,none,0
"""


class ReportTest(unittest.TestCase):
    def test_rates_and_timing(self):
        text = summarize(io.StringIO(BASE + """same,1,3,match,100,none,0
same,2,3,retry,999,retry,1
same,3,3,reject,50,none,0
different,1,3,reject,5,none,0
different,2,3,reject,7,none,0
different,3,3,match,11,none,0
close,1,1,ok,1,none,0
"""))
        self.assertIn("FRR  1/2 (50.0%)", text)
        self.assertIn("FAR  1/3 (33.3%)", text)
        self.assertIn("中位数 75 ms，P95 100 ms", text)
        self.assertIn("警告", text)
        self.assertNotIn("测试未完成", text)

    def test_partial(self):
        text = summarize(io.StringIO(BASE + "same,1,4,error,25000,timeout,19\n"))
        self.assertIn("错误 1", text)
        self.assertIn("未完成", text)
        self.assertNotIn("%", text)

    def test_probe(self):
        text = summarize(io.StringIO(HEADER + "node,1,1,missing,0,none,0\n"))
        self.assertIn("missing", text)
        self.assertNotIn("FAR", text)

    def test_invalid(self):
        for item in (BASE + BASE, BASE + "same,2,4,match,0,none,0\n", "", HEADER):
            with self.assertRaises(ValueError):
                summarize(io.StringIO(item))
