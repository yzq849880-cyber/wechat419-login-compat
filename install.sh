#!/bin/bash
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
APP="/Applications/WeChat-4.1.9-wechat-use.app"
LABEL="local.wechat419.login-compat"
INSTALL_DIR="$HOME/Library/Application Support/wechat-419-login-helper"
PLIST="$HOME/Library/LaunchAgents/$LABEL.plist"

if [ ! -d "$APP" ]; then
  echo "ERROR: $APP was not found." >&2
  echo "This tool targets the dedicated WeChat 4.1.9 clone at that exact path." >&2
  exit 1
fi

mkdir -p "$INSTALL_DIR/src" "$HOME/Library/LaunchAgents"
install -m 700 "$DIR/build.sh" "$INSTALL_DIR/build.sh"
install -m 700 "$DIR/scripts/login-compat-helper.sh" "$INSTALL_DIR/login-compat-helper.sh"
install -m 600 "$DIR/login-compat.entitlements" "$INSTALL_DIR/login-compat.entitlements"
install -m 600 "$DIR/README.md" "$INSTALL_DIR/README.md"
install -m 600 "$DIR/src/wechat419-login-compat.c" "$INSTALL_DIR/src/wechat419-login-compat.c"
chmod 700 "$INSTALL_DIR" "$INSTALL_DIR/src"

if [ "${SKIP_BUILD:-0}" != "1" ]; then
  "$INSTALL_DIR/build.sh"
fi

cat > "$PLIST" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>Label</key>
  <string>$LABEL</string>
  <key>ProgramArguments</key>
  <array>
    <string>/bin/bash</string>
    <string>$INSTALL_DIR/login-compat-helper.sh</string>
  </array>
  <key>RunAtLoad</key>
  <true/>
  <key>KeepAlive</key>
  <true/>
  <key>ThrottleInterval</key>
  <integer>5</integer>
  <key>StandardOutPath</key>
  <string>$HOME/Library/Logs/wechat-419-login-compat.log</string>
  <key>StandardErrorPath</key>
  <string>$HOME/Library/Logs/wechat-419-login-compat.err.log</string>
</dict>
</plist>
EOF
chmod 600 "$PLIST"

launchctl bootout "gui/$(id -u)/$LABEL" 2>/dev/null || true
launchctl bootstrap "gui/$(id -u)" "$PLIST"
echo "Installed. Helper label: $LABEL"
echo "Binary: $INSTALL_DIR/wechat419-login-compat"
echo "Source: $INSTALL_DIR/src/wechat419-login-compat.c"
