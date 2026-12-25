#!/usr/bin/env python3
"""Describes a failed CI job: the errors of the build or the failed tests, as Markdown.

Usage: describe_failure.py <title> <workspace>

Reads what the earlier steps left in the build folder of each repository under the workspace: build.log of the build
scripts and Testing/tests.xml of CTest. The text is printed and added to the summary of the job, and it becomes the
output "report" of the step, from which the workflow writes the comment of the pull request.
"""
import os
import re
import sys
import uuid
import xml.etree.ElementTree as ElementTree
from pathlib import Path

BUILD_DIR = "Build/CMake/build-release"
MAX_LINES = 60
MAX_TESTS = 20
MAX_LINES_PER_TEST = 12
MAX_LINE_LENGTH = 300
FALLBACK_LINES = 8

NEXT_STEP = re.compile(r"\[\d+/\d+\] |ninja: |FAILED: ")
# GCC and Clang, MSVC and its linker, the GNU linker, CMake
ERROR = re.compile(r"\berror( [A-Z]+\d+)?\s*:|undefined reference to|multiple definition of|CMake Error")
TEST_FAILURE = re.compile(r"(FAIL!|XPASS|QFATAL)\s*:")
# The compared values and the place of a failure, printed below it
TEST_DETAIL = re.compile(r"\s+\S|.*: failure location$")


def last_lines(lines):
    return [line for line in lines if line.strip()][-FALLBACK_LINES:]


def configure_errors(lines):
    """Returns each CMake error with the three lines that say what is wrong."""
    errors = []
    for index, line in enumerate(lines):
        if line.startswith("CMake Error"):
            errors += [line] + [text for text in lines[index + 1:index + 6] if text.strip()][:3]

    return errors


def build_errors(lines):
    """Returns the error lines of each failed step of ninja, or the end of its output when no line looks like an error."""
    errors = []
    index = 0
    while index < len(lines):
        if not lines[index].startswith("FAILED: "):
            index += 1
            continue

        # The line after FAILED is the command
        start = index + 2
        index = start
        while index < len(lines) and not NEXT_STEP.match(lines[index]):
            index += 1

        output = lines[start:index]
        found = []
        for position, line in enumerate(output):
            if line.startswith("CMake Error"):
                found += configure_errors(output[position:position + 6])
            elif ERROR.search(line):
                found.append(line)
        errors += [lines[start - 2]] + (found or last_lines(output))

    return errors


def describe_build(log_path):
    """Returns the error lines of one build log, empty when the build passed."""
    lines = log_path.read_text(encoding="utf-8", errors="replace").splitlines()
    errors = build_errors(lines)
    if errors:
        return errors

    if any(line.startswith("ninja: ") and "error" in line for line in lines):
        return last_lines(lines)

    # The configure step stops the job before ninja runs
    if any(line.startswith("-- Configuring incomplete") for line in lines):
        return configure_errors(lines) or last_lines(lines)

    return []


def describe_test(output):
    """Returns the failures in the output of a test program, or its end when it crashed or was stopped."""
    lines = output.splitlines()
    failures = []
    for index, line in enumerate(lines):
        if not TEST_FAILURE.match(line):
            continue

        failures.append(line)
        for detail in lines[index + 1:index + 5]:
            if not TEST_DETAIL.match(detail):
                break
            failures.append(detail)

    return failures or last_lines(lines) or ["The program printed nothing."]


def failed_tests(report_path):
    """Returns the failed tests of a JUnit report of CTest as pairs of a title and lines."""
    tests = []
    for case in ElementTree.parse(report_path).getroot().iter("testcase"):
        failure = case.find("failure")
        if failure is not None:
            title = "%s: %s" % (case.get("name"), (failure.get("message") or "Failed").strip())
            tests.append((title, describe_test(case.findtext("system-out") or "")))

    return tests


def code_block(lines, workspace, limit):
    """Returns the lines as a code block, without repeated lines and without the path of the workspace."""
    prefix = re.compile(re.escape(str(workspace)).replace(r"\\", "/").replace("/", r"[\\/]") + r"[\\/]", re.IGNORECASE)
    texts = []
    for line in lines:
        text = prefix.sub("", line).replace("```", "'''").rstrip()[:MAX_LINE_LENGTH]
        if text not in texts:
            texts.append(text)
    if len(texts) > limit:
        texts = texts[:limit] + ["... %d more lines, see the log of the job" % (len(texts) - limit)]

    return "```\n%s\n```\n" % "\n".join(texts)


def describe(title, workspace):
    """Returns the headline and the Markdown text of the job."""
    for log_path in sorted(workspace.glob("*/%s/build.log" % BUILD_DIR)):
        errors = describe_build(log_path)
        if errors:
            repository = log_path.relative_to(workspace).parts[0]
            headline = "%s: the build of %s failed" % (title, repository)
            return headline, "### %s\n\n%s" % (headline, code_block(errors, workspace, MAX_LINES))

    tests = []
    for report_path in sorted(workspace.glob("*/%s/Testing/tests.xml" % BUILD_DIR)):
        tests += failed_tests(report_path)
    if tests:
        headline = "%s: %d %s failed" % (title, len(tests), "test program" if len(tests) == 1 else "test programs")
        limit = max(3, min(MAX_LINES_PER_TEST, MAX_LINES // len(tests)))
        sections = ["**%s**\n%s" % (name, code_block(lines, workspace, limit)) for name, lines in tests[:MAX_TESTS]]
        if len(tests) > MAX_TESTS:
            sections.append("... and %d more, see the log of the job\n" % (len(tests) - MAX_TESTS))
        return headline, "### %s\n\n%s" % (headline, "\n".join(sections))

    headline = "%s: failed without a build error or a failed test" % title
    return headline, "### %s\n\nThe log of the job tells the reason.\n" % headline


def main():
    title = sys.argv[1]
    headline, text = describe(title, Path(sys.argv[2]).resolve())
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    print(text)
    print("::error title=CI::%s" % headline)

    summary_path = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary_path:
        with open(summary_path, "a", encoding="utf-8", newline="\n") as summary:
            summary.write(text + "\n")

    output_path = os.environ.get("GITHUB_OUTPUT")
    if output_path:
        delimiter = uuid.uuid4().hex
        with open(output_path, "a", encoding="utf-8", newline="\n") as output:
            output.write("report<<%s\n%s\n%s\n" % (delimiter, text, delimiter))


if __name__ == "__main__":
    main()
