# SPDX-License-Identifier: MIT
"""Exercise 44.1 starter: a hook before each shell command. It looks for substrings."""
import json
import sys


def decide(event):
    if event.get("tool_name") != "Bash":
        return 0, ""
    command = event["tool_input"]["command"]
    # TODO: split the command, read its words as the shell does, and recognize every form.
    if "git push --force" in command:
        return 2, "forced push"
    if "rm -rf" in command:
        return 2, "recursive forced removal"
    if ".env" in command:
        return 2, "secrets file"
    return 0, ""


def main(stdin_text):
    status, message = decide(json.loads(stdin_text))  # TODO: bad input must not let it run
    if message:
        print(message, file=sys.stderr)
    return status


if __name__ == "__main__":
    sys.exit(main(sys.stdin.read()))
