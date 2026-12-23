# WeChat 4.1.9 login compatibility helper

A standalone macOS arm64 helper that lets the dedicated WeChat 4.1.9 clone pass Tencent's "current version is outdated" check.

Tested on macOS 27.2.1 (arm64) with WeChat 4.1.9, build `268602`, at:

```text
/Applications/WeChat-4.1.9-wechat-use.app
```

The app bundle id is `com.tencent.xinWeChat419WechatUse` and it must have the `get-task-allow` entitlement.

## What it does

On every WeChat launch it:

1. waits for the dedicated WeChat process;
2. scans writable `Malloc` regions for the string `UnifiedPCMac`;
3. reads the 32-bit value 0x28 bytes before that string (the client version);
4. changes `0xF264193A` (4.1.9, build 268602) to `0xF2642036` (4.2.0.54, build 270390) in process memory.

The change is memory-only. It is discarded when WeChat quits and is reapplied at the next launch. The helper does **not** modify the app bundle, extract database keys, or access the network.

## Requirements

- macOS arm64
- Xcode Command Line Tools (`clang`, `codesign`)
- The dedicated WeChat 4.1.9 clone at the exact path above, with `get-task-allow` and auto-update disabled, kept at build `268602`

## Build

```bash
./build.sh
```

## Prebuilt binary

An arm64 build is available at [`bin/wechat419-login-compat`](bin/wechat419-login-compat) and on the GitHub Releases page. It is ad-hoc signed with the same entitlement. A downloaded copy may be quarantined by macOS; if needed, remove the quarantine attribute:

```bash
xattr -d com.apple.quarantine wechat419-login-compat
```

## Install

```bash
./install.sh
```

`install.sh` copies the source and helper to `~/Library/Application Support/wechat-419-login-helper`, builds and signs the binary, writes `~/Library/LaunchAgents/local.wechat419.login-compat.plist`, and loads the LaunchAgent. The helper then runs at login and watches for the dedicated WeChat app.

## Verify

```bash
"$HOME/Library/Application Support/wechat-419-login-helper/wechat419-login-compat" --check \
  "$(pgrep -f '/Applications/WeChat-4.1.9-wechat-use.app/Contents/MacOS/WeChat$' | head -1)"
```

It prints `compatible` when the patch is active.

## Uninstall

```bash
launchctl bootout "gui/$(id -u)/local.wechat419.login-compat"
rm -f "$HOME/Library/LaunchAgents/local.wechat419.login-compat.plist"
rm -rf "$HOME/Library/Application Support/wechat-419-login-helper"
```

## Limitations and risks

- Not affiliated with or supported by Tencent. It bypasses a server-side version check and may violate Tencent's terms; use at your own risk. Account restrictions are possible.
- Only the exact app path/build above is supported. If Tencent changes the login protocol, or the app is updated or re-signed, the helper can stop working.
- The binary is ad-hoc signed with `com.apple.security.cs.debugger` so it can access the app's task port.
- The tool relies on `UnifiedPCMac` being in the same heap object at the same 0x28 offset. A future OS or app change may break that layout.
- It does not extract SQLCipher/database keys or read chat content.

## License

MIT. See [LICENSE](LICENSE).
