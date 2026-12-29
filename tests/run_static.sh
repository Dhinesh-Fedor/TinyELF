#!/bin/sh
# Runs an ordinary static C program through the loader and checks its output.
build=$1

expected='argc=3
argv[1]=one
argv[2]=two words
env=from-shell
auxv=ok
float=4.50
atexit ran'

actual=$(TINYELF_TEST=from-shell "./$build/tinyelf" "./$build/hello_static" one "two words" 2>/dev/null)
status=$?
if [ "$actual" != "$expected" ] || [ "$status" -ne 7 ]; then
  printf 'static program failed (exit status %s):\n%s\n' "$status" "$actual" >&2
  exit 1
fi

"./$build/tinyelf" "./$build/hello_dynamic" >/dev/null 2>&1
status=$?
if [ "$status" -ne 1 ]; then
  printf 'dynamic program: exit status %s, expected 1\n' "$status" >&2
  exit 1
fi
