# SPDX-License-Identifier: MIT
"""Exercise 44.1: a hook before each shell command that fails closed.

Claude Code runs a PreToolUse hook with the event as JSON on standard input; exit status 2
blocks the call and shows standard error to the agent, while any other failure only reports an
error and lets the call run. So the hook refuses what it cannot read."""
import json
import re
import shlex
import sys

SEPARATORS = re.compile(r"&&|\|\||;|\|")


def simple_commands(command):
    """The words of each simple command, split at && || ; | outside quotes."""
    lexer = shlex.shlex(command, posix=True, punctuation_chars="&|;")
    lexer.whitespace_split = True
    words, out = [], []
    for token in lexer:
        if SEPARATORS.fullmatch(token):
            out.append(words)
            words = []
        else:
            words.append(token)
    out.append(words)
    return [w for w in out if w]


def forced_push(words):
    if not words or words[0] != "git":
        return False
    i = 1
    while i < len(words) and words[i].startswith("-"):  # git -C DIR, git -c key=value
        i += 2 if words[i] in ("-C", "-c") else 1
    if i >= len(words) or words[i] != "push":
        return False
    for w in words[i + 1:]:
        if w in ("--force", "--force-with-lease") or w.startswith("--force-with-lease="):
            return True
        if re.fullmatch(r"-[a-zA-Z]+", w) and "f" in w:
            return True
        if w.startswith("+"):
            return True
    return False


def forced_recursive_rm(words):
    if not words or words[0] != "rm":
        return False
    recursive = forced = False
    for w in words[1:]:
        if w == "--":
            break
        if w in ("--recursive",):
            recursive = True
        elif w == "--force":
            forced = True
        elif re.fullmatch(r"-[a-zA-Z]+", w):
            recursive |= "r" in w or "R" in w
            forced |= "f" in w
    return recursive and forced


def secret(words):
    for w in words:
        name = w.rsplit("/", 1)[-1]
        if re.fullmatch(r"\.env(\.[\w.-]+)?", name) or re.match(r"(~|\$HOME)/\.ssh(/|$)", w):
            return True
    return False


RULES = [(forced_push, "a forced push rewrites published history (SDP section 5)"),
         (forced_recursive_rm, "a recursive forced removal is refused; remove what you mean"),
         (secret, "a secrets file is never read into an agent's context")]


def decide(event):
    if not isinstance(event, dict):
        return 2, "the hook's input is not an event"
    if event.get("tool_name") != "Bash":
        return 0, ""
    tool_input = event.get("tool_input")  # a list or a string here would crash .get: exit 1
    command = tool_input.get("command") if isinstance(tool_input, dict) else None
    if not isinstance(command, str) or not command.strip():
        return 2, "a Bash event without a command"
    try:
        commands = simple_commands(command)
    except ValueError as e:  # an unclosed quote: refuse what cannot be read
        return 2, f"the command cannot be read: {e}"
    for words in commands:
        for rule, reason in RULES:
            if rule(words):
                return 2, f"refused: {reason}: {' '.join(words)}"
    return 0, ""


def main(stdin_text):
    try:
        event = json.loads(stdin_text)
    except ValueError:
        print("refused: the hook's input is not JSON", file=sys.stderr)
        return 2
    status, message = decide(event)
    if message:
        print(message, file=sys.stderr)
    return status


if __name__ == "__main__":
    sys.exit(main(sys.stdin.read()))
