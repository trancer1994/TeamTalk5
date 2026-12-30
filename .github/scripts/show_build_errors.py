"""Shows the errors in the newest build log as messages on the GitHub page of the build.

GitHub shows ten messages of each kind for a step, of 4096 characters each, so the errors are
put together into as few messages as possible.
"""
import os
import re
import sys
from pathlib import Path

SIZE = 3800
KINDS = ["error"] * 10 + ["warning"] * 10 + ["notice"] * 9

IS_ERROR = re.compile(r"\berror\b ?:|\berror generated|\berrors generated|CMake Error|^ld: |^clang: "
                      r"|Undefined symbols|BUILD FAILED|FAILED:|No such file|\*\*\* \[", re.IGNORECASE)
# The lines after these say what is wrong
SAYS_MORE = re.compile(r"CMake Error|Undefined symbols|linker command failed", re.IGNORECASE)


def errors_in(lines):
    found, more = [], 0
    for line in lines:
        if IS_ERROR.search(line):
            more = 12 if SAYS_MORE.search(line) else 0
        elif more and line.strip():
            more -= 1
        else:
            continue
        if line not in found:  # one header can give the same error in many files
            found.append(line)
    return found


def messages(lines):
    text = ""
    for line in lines:
        line = line[:600]
        if text and len(text) + len(line) + 1 > SIZE:
            yield text
            text = ""
        text += line + "\n"
    if text:
        yield text


def main():
    logs = sorted(Path(sys.argv[1]).glob("*.log"))
    if not logs:
        print("::error title=No log::The build stopped before anything was compiled")
        return
    log = logs[-1]
    folder = os.environ.get("GITHUB_WORKSPACE", "")
    text = log.read_text(encoding="utf-8", errors="replace")
    if folder:
        text = text.replace(folder + "/", "")
    lines = [line.rstrip() for line in text.splitlines()]

    found = errors_in(lines)
    all_messages = list(messages(found or lines[-60:]))
    for number, (kind, message) in enumerate(zip(KINDS, all_messages), 1):
        message = message.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
        print(f"::{kind} title={log.stem} {number} of {len(all_messages)}::{message}")
    if len(all_messages) > len(KINDS):
        print(f"::notice title=More errors::{len(all_messages) - len(KINDS)} more messages are only in the logs")


main()
