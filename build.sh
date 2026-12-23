#!/bin/bash
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
clang -O2 -pthread -o "$DIR/wechat419-login-compat" "$DIR/src/wechat419-login-compat.c" -lproc
codesign --force --sign - --entitlements "$DIR/login-compat.entitlements" "$DIR/wechat419-login-compat"
