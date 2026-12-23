历史补丁版本留档（仅审计用途；reapply 与 rollback 均绝不读取本目录，也不会恢复这里的任何文件）：

一、原生 Helper（XWinTabHelper.dll.so）演进链：
1. XWinTabHelper.dll.so.v1
   sha256 = 295f0c2a5e2c9ac36d464f502d1c5d095868501adae6464ff4b695a676308175
   首次部署 v1：把 XI1 input_info 迭代器 .rem（剩余 class 记录条数）误当字节数与 sizeof 比较，
   导致真机 stylus 后剩余 class 数不足时拒选真笔（Load()=1 但 GetSelectedDevice()=NULL，「启动看脸」直接代码根因之一）。
2. XWinTabHelper.dll.so.v2
   sha256 = ac7d42ea479a4041b1209a4d9c8c42085df4d81453f12e9746c26165ba72426a
   中间版 v2：修复 rem 步长（xi1_input_info_stride）与设备枚举预校验，真机可选中 id=10；
   后续审计发现 QueryDeviceState 解析仍用 libxcb iterator，畸形/截断回复下存在堆越界读与非原子部分更新。
3. XWinTabHelper.dll.so.v3
   sha256 = b8ccdda7f3966f25e7bb875519b01990b7cf7e72a74088b2e9f3d2ca22a19b44
   中间版 v3：重写 QDS 为纯整数全量预校验+手动游标+原子 fail-closed（QDS 堆越界读清零）；
   后续在核对其他 reply 解析面时发现 OpenDevice 的 get_event_classes 仍信任未校验的 num_classes 字节，
   畸形 OpenDevice 回复可触发堆越界读（A2 与主控均用真实线级 libxcb ASan 独立复现；正常 X server 不触发、无越界写）。
   已由最终 v4 替代。

二、PE WinTab（wintab32.dll）演进：
1. wintab32.dll.v1
   sha256 = b00ec1cebcb65ec232ff65b8f452370cae2ed530b4ffabbc8892263e273febc1
   首次部署 PE v1：具备热插拔、pre-leave release、WTPacketsGet 不跨 prox 等能力，
   但光标同步标志在队列外被旧 normal 包抢走、pkTime 强递增导致未来漂移、Peek/Get 截断不一致。已由最终 v2 替代。

最终生产部署版本（同步在 ../patched-binaries/ 与 manifest.json 的 deployed_sha256）：
- wintab32.dll (PE v2)          sha256 = e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4  (源码 WinTab.c sha256 = 7da9ac87980e3c0376e732cc11dfe873a23b8af033b831121a1effabdb3bb041)
- XWinTabHelper.dll.so (v4)     sha256 = e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313  (源码 XWinTabHelper.c sha256 = c2f1e7cdacd9dfa547766732a8160babe7076cbdc0ed6a183f096cd678f2bb30)
