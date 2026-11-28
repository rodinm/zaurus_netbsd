#!/usr/bin/env python3
"""
Interactive Test Runner for NetBSD Zaurus OS QEMU Boot Verification.
Runs test cases with real-time feedback, execution time profiling, and clean summary tables.
"""

import sys
import time
import unittest
from pathlib import Path

# Add project root to sys.path
ROOT_DIR = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT_DIR))

from tests.test_qemu_boot import TestZaurusQemuBoot

# ANSI Color formatting
GREEN = "\033[92m"
RED = "\033[91m"
YELLOW = "\033[93m"
CYAN = "\033[96m"
BOLD = "\033[1m"
RESET = "\033[0m"


class CustomTestResult(unittest.TestResult):
    def __init__(self):
        super().__init__()
        self.results = []
        self._current_start = 0

    def startTest(self, test):
        super().startTest(test)
        self._current_start = time.time()
        test_doc = test.shortDescription() or test._testMethodName
        print(f"  {CYAN}▸ Running:{RESET} {BOLD}{test._testMethodName}{RESET} ({test_doc})...", end="", flush=True)

    def addSuccess(self, test):
        super().addSuccess(test)
        duration = time.time() - self._current_start
        print(f"\r  [{GREEN}PASS{RESET}] {BOLD}{test._testMethodName}{RESET} ({duration:.2f}s)                ")
        self.results.append((test, "PASS", duration, None))

    def addFailure(self, test, err):
        super().addFailure(test, err)
        duration = time.time() - self._current_start
        print(f"\r  [{RED}FAIL{RESET}] {BOLD}{test._testMethodName}{RESET} ({duration:.2f}s)                ")
        self.results.append((test, "FAIL", duration, err))

    def addError(self, test, err):
        super().addError(test, err)
        duration = time.time() - self._current_start
        print(f"\r  [{RED}ERROR{RESET}] {BOLD}{test._testMethodName}{RESET} ({duration:.2f}s)               ")
        self.results.append((test, "ERROR", duration, err))


def main():
    print(f"\n{BOLD}======================================================================{RESET}")
    print(f"{BOLD}   NetBSD 10.2 (Sharp Zaurus / QEMU) - Automated Boot Test Suite       {RESET}")
    print(f"{BOLD}======================================================================{RESET}\n")

    loader = unittest.TestLoader()
    suite = loader.loadTestsFromTestCase(TestZaurusQemuBoot)

    runner_result = CustomTestResult()
    start_total = time.time()

    suite.run(runner_result)

    total_time = time.time() - start_total
    passed = len([r for r in runner_result.results if r[1] == "PASS"])
    failed = len([r for r in runner_result.results if r[1] in ("FAIL", "ERROR")])

    print(f"\n{BOLD}----------------------------------------------------------------------{RESET}")
    print(f"{BOLD}Test Summary Report:{RESET}")
    print(f"----------------------------------------------------------------------")
    for test, status, duration, err in runner_result.results:
        status_str = f"{GREEN}PASS{RESET}" if status == "PASS" else f"{RED}{status}{RESET}"
        doc = (test.shortDescription() or "").split(".")[0]
        print(f"  [{status_str}] {test._testMethodName:<36} {duration:>6.2f}s  {doc}")

    print(f"----------------------------------------------------------------------")
    summary_color = GREEN if failed == 0 else RED
    print(f"Total: {len(runner_result.results)} tests | {GREEN}Passed: {passed}{RESET} | {summary_color}Failed: {failed}{RESET} | Duration: {total_time:.2f}s")
    print(f"{BOLD}======================================================================{RESET}\n")

    if failed > 0:
        print(f"{RED}{BOLD}Failures and Errors Details:{RESET}")
        for test, status, duration, err in runner_result.results:
            if status in ("FAIL", "ERROR"):
                print(f"\n{RED}--- {test._testMethodName} ---{RESET}")
                import traceback
                traceback.print_exception(*err)
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
