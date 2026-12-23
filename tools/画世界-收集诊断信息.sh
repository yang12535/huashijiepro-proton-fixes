#!/usr/bin/env bash
# 收集画世界 Pro 在 Proton 下的排障日志与环境摘要（自动脱敏，不读取画稿 drafts）
# 可选参数：输出目录（默认写到当前用户家目录 ~）
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec python3 "$DIR/hsj_tool.py" diag "$@"
