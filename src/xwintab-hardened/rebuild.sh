#!/usr/bin/env bash
# 自包含候选构建脚本：只在本地输出目录生成候选二进制，绝不自动写入 Steam prefix，也不使用 rm。
# 用法：
#   bash rebuild.sh [输出目录]                 # 构建 PE wintab32.dll；若找到 winegcc 工具链则同时构建 helper .so
#   bash rebuild.sh [输出目录] --pe-only       # 只构建 PE wintab32.dll（只需 x86_64-w64-mingw32-gcc）
#   bash rebuild.sh [输出目录] --helper-only   # 只构建 helper XWinTabHelper.dll.so（需 winegcc + xcb/xinput.h）
# helper 工具链可用环境变量 HSJ_WINE_TOOLS 指定（包含 usr/lib/wine/winegcc 的 wine-tools 根目录）；
# xcb/xinput.h 头文件目录可用 HSJ_XCB_INCLUDE 指定（包含 xcb/xinput.h 的 include 目录）。
set -euo pipefail
SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT_DIR="${1:-$SRC_DIR/build-out}"
MODE="${2:-all}"
case "$OUT_DIR" in /*) ;; *) OUT_DIR="$(pwd)/$OUT_DIR";; esac

build_pe() {
  mkdir -p "$OUT_DIR/pe"
  cp "$SRC_DIR/WinTab.c" "$SRC_DIR/wintab32.def" "$SRC_DIR/wintab.h" "$SRC_DIR/XWinTabTypes.h" "$OUT_DIR/pe/"
  (
    cd "$OUT_DIR/pe"
    x86_64-w64-mingw32-gcc -shared -O2 -Wall -Wextra -Werror \
      -o wintab32.dll WinTab.c wintab32.def -I. -lm
  )
  cp "$OUT_DIR/pe/wintab32.dll" "$OUT_DIR/wintab32.dll"
  echo "[OK] PE 构建完成: $OUT_DIR/wintab32.dll"
  sha256sum "$OUT_DIR/wintab32.dll"
}

build_helper() {
  WT_TOOLS="${HSJ_WINE_TOOLS:-}"
  if [ -z "$WT_TOOLS" ]; then
    LOCAL_WT="/home/yangtim/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-xwintab/wine-tools"
    if [ -x "$LOCAL_WT/usr/lib/wine/winegcc" ]; then
      WT_TOOLS="$LOCAL_WT"
    elif command -v winegcc >/dev/null 2>&1; then
      WINEGCC="$(command -v winegcc)"
      WINEBUILD_BIN="$(command -v winebuild 2>/dev/null || true)"
      WINE_UNIX_LIB="/usr/lib/x86_64-linux-gnu/wine/x86_64-unix"
    else
      echo "[跳过 helper] 未找到 winegcc 工具链（PE 部分不受影响）。可设 HSJ_WINE_TOOLS 后重试。"
      return 0
    fi
  fi
  if [ -n "$WT_TOOLS" ]; then
    WINEGCC="$WT_TOOLS/usr/lib/wine/winegcc"
    WINEBUILD_BIN="$WT_TOOLS/usr/lib/wine/winebuild"
    WINE_UNIX_LIB="$WT_TOOLS/usr/lib/x86_64-linux-gnu/wine/x86_64-unix"
    if [ ! -x "$WINEGCC" ]; then
      echo "[错误] 指定的 HSJ_WINE_TOOLS 下找不到可执行 winegcc：$WINEGCC" >&2
      return 1
    fi
  fi

  XCB_INC="${HSJ_XCB_INCLUDE:-/usr/include}"
  if [ ! -f "$XCB_INC/xcb/xinput.h" ]; then
    LOCAL_INC="/home/yangtim/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-xwintab/sysroot/usr/include"
    if [ -f "$LOCAL_INC/xcb/xinput.h" ]; then
      XCB_INC="$LOCAL_INC"
    else
      echo "[跳过 helper] 找不到 xcb/xinput.h（PE 已成功构建）。请安装 libxcb-xinput-dev 或设 HSJ_XCB_INCLUDE。" >&2
      return 0
    fi
  fi

  mkdir -p "$OUT_DIR/helper/liblinks"
  ln -sf /lib/x86_64-linux-gnu/libxcb.so.1 "$OUT_DIR/helper/liblinks/libxcb.so"
  ln -sf /lib/x86_64-linux-gnu/libxcb-xinput.so.0 "$OUT_DIR/helper/liblinks/libxcb-xinput.so"

  if [ -n "${WINEBUILD_BIN:-}" ] && [ -x "$WINEBUILD_BIN" ]; then
    export WINEBUILD="$WINEBUILD_BIN"
  fi
  "$WINEGCC" -shared -O2 -Wall -Wextra -Werror \
    -o "$OUT_DIR/helper/XWinTabHelper.dll.so" \
    "$SRC_DIR/XWinTabHelper.c" "$SRC_DIR/XWinTabHelper.dll.spec" \
    -I"$XCB_INC" -I"$SRC_DIR" \
    -L"$WINE_UNIX_LIB" -L"$OUT_DIR/helper/liblinks" -lxcb -lxcb-xinput
  cp "$OUT_DIR/helper/XWinTabHelper.dll.so" "$OUT_DIR/XWinTabHelper.dll.so"
  echo "[OK] Helper 构建完成: $OUT_DIR/XWinTabHelper.dll.so"
  sha256sum "$OUT_DIR/XWinTabHelper.dll.so"
}

case "$MODE" in
  --pe-only) build_pe ;;
  --helper-only) build_helper ;;
  all) build_pe; build_helper ;;
  *) echo "未知模式: $MODE（支持默认 / --pe-only / --helper-only）" >&2; exit 2 ;;
esac
echo "[提示] 本脚本只生成候选文件，不触碰生产 prefix。"
