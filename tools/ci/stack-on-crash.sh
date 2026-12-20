#!/bin/sh

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Runs a command under gdb (Linux, the CI) : when it crashes, or a signal stops it (the
# SIGTERM of a timeout), the stack of each of its threads is printed, and this exits with
# 134. Otherwise its exit code is the command's.
#
#   sh tools/ci/stack-on-crash.sh <command> [arguments]
#
# The job of Linux runs in a container, where the place the system writes the memory of a
# process that crashes (kernel.core_pattern) can't be changed : gdb is the way to the stack.
# Nothing in nidium uses SIGSEGV on purpose (V8's trap handler of WebAssembly isn't
# installed), so a SIGSEGV is a crash. SIGPIPE is a socket closed by the other side.

if ! command -v gdb > /dev/null; then
    exec "$@"
fi

script=$(mktemp)
trap 'rm -f "$script"' EXIT

cat > "$script" << 'EOF'
set pagination off
set confirm off
set print thread-events off
set print inferior-events off
set disable-randomization off
handle SIGPIPE nostop noprint pass
run
if $_isvoid($_exitcode)
  echo \n--- The program stopped (stack-on-crash.sh) ---\n
  info program
  echo \n
  thread apply all bt 40
  kill
  quit 134
end
quit $_exitcode
EOF

gdb -q -batch -x "$script" --args "$@"
