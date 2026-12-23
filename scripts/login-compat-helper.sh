#!/bin/bash
BIN="$HOME/Library/Application Support/wechat-419-login-helper/wechat419-login-compat"
APP="/Applications/WeChat-4.1.9-wechat-use.app/Contents/MacOS/WeChat"
while true; do
  PID=$(/usr/bin/pgrep -f "${APP}$" | /usr/bin/head -1)
  if [ -n "$PID" ]; then
    while kill -0 "$PID" 2>/dev/null; do
      "$BIN" "$PID" >/dev/null 2>&1
      if [ $? -eq 0 ]; then break; fi
      /bin/sleep 0.1
    done
    while kill -0 "$PID" 2>/dev/null; do /bin/sleep 0.5; done
  fi
  /bin/sleep 0.2
done
