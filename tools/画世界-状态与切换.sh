#!/usr/bin/env bash
# 画世界 Pro 渲染/启动项/日志开关与状态查询工具
# 注意：凡修改 Steam LaunchOptions 或 AllowOverlay 的操作，必须先在 Steam 托盘右键「退出」完全关闭 Steam！
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [ "$#" -eq 0 ]; then
  exec python3 "$DIR/hsj_tool.py" status
else
  exec python3 "$DIR/hsj_tool.py" "$@"
fi
