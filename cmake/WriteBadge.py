#!/usr/bin/env python3
"""Writes a shields.io endpoint JSON file for one README badge.

Usage:
    WriteBadge.py junit LABEL JUNIT.xml OUTPUT.json
    WriteBadge.py coverage COVERAGE.json OUTPUT.json

junit: reads the CTest JUnit report. The message is "passing [passed/run]" when no test
failed, and "failing [passed/run]" otherwise. Disabled tests are not counted as run.

coverage: reads the gcovr JSON written by the coverage target and shows the line
coverage of lib/, counted per source site as CoverageSites.py counts it.

When the input file is missing, the badge says "no results" in red. That happens when
the build or the test run stopped before it wrote its report.
"""

import json
import os
import sys
import xml.etree.ElementTree as ET

from CoverageSites import percent, read_sites

USAGE = """usage: WriteBadge.py junit LABEL JUNIT.xml OUTPUT.json
       WriteBadge.py coverage COVERAGE.json OUTPUT.json"""


def badge(label, message, color):
    return {"schemaVersion": 1, "label": label, "message": message, "color": color}


def junit_badge(label, path):
    suite = ET.parse(path).getroot()
    total = int(suite.get("tests", "0"))
    disabled = int(suite.get("disabled", "0"))
    skipped = int(suite.get("skipped", "0"))
    failed = int(suite.get("failures", "0")) + int(suite.get("errors", "0"))

    run = total - disabled - skipped
    passed = run - failed
    if failed:
        return badge(label, f"failing [{passed}/{run}]", "red")
    return badge(label, f"passing [{passed}/{run}]", "brightgreen")


def coverage_badge(path):
    lines, _, _, _ = read_sites(path)
    value = percent(sum(lines.values()), len(lines))
    if value >= 80:
        color = "brightgreen"
    elif value >= 60:
        color = "yellow"
    else:
        color = "red"
    return badge("coverage", f"{value:.1f}%", color)


def main(argv):
    if len(argv) == 5 and argv[1] == "junit":
        label, source, output = argv[2], argv[3], argv[4]
        if os.path.exists(source):
            data = junit_badge(label, source)
        else:
            data = badge(label, "no results", "red")
    elif len(argv) == 4 and argv[1] == "coverage":
        source, output = argv[2], argv[3]
        if os.path.exists(source):
            data = coverage_badge(source)
        else:
            data = badge("coverage", "no results", "red")
    else:
        print(USAGE, file=sys.stderr)
        return 2

    os.makedirs(os.path.dirname(output) or ".", exist_ok=True)
    with open(output, "w", encoding="utf-8") as handle:
        json.dump(data, handle, indent=2)
        handle.write("\n")
    print(f"{output}: {data['label']} {data['message']}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
