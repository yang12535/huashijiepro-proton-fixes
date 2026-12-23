#!/usr/bin/env bash
# 画世界 Pro 一键/分项回滚（字段级合并恢复，不整份覆盖用户配置；默认回滚全部）
# 用法：
#   bash 画世界-一键回滚.sh                          # 回滚全部部署项
#   bash 画世界-一键回滚.sh --only wintab            # 只回滚数位板两个 DLL
#   bash 画世界-一键回滚.sh --only launchoptions,overlay
#   bash 画世界-一键回滚.sh --only draw-type
# 注意：回滚 DLL 前关闭画世界；回滚启动项前完全退出 Steam。
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [ "$#" -eq 0 ]; then
  exec python3 "$DIR/hsj_tool.py" rollback
else
  exec python3 "$DIR/hsj_tool.py" rollback "$@"
fi
