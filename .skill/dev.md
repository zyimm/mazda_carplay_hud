---
name: mazda-desaysv-g5-hud-dev
description: 马自达悦联德赛西威 G5 平台 (KD5J-31-042) CarPlay 投屏原车 HUD 项目的开发、Ubuntu 26.04 交叉编译及防变砖固件打包规范。
---

# 马自达德赛西威 G5 CarPlay-HUD 开发规范

每当修改本项目的 C++ Hook 代码、iAP2 协议解析逻辑、`SVPRmtAdapter` HUD 控制指令或固件重打包脚本时，必须严格遵守以下规范与防变砖红线。

## 1. 目标硬件与编译环境约束
- **SoC 与架构**：TI DRA7xx（ARMv7-A Cortex-A15，NEON，硬浮点 `arm-linux-gnueabihf`）。
- **车机系统平台**：德赛西威 Desay SV SVP G5（`KD5J-31-042`，Linux 内核 ~3.14，GLIBC ~2.21）。
- **宿主机编译环境**：Ubuntu 26.04 使用 `arm-linux-gnueabihf-g++`。
  - **关键 ABI 红线**：`Makefile` 中必须保留 `-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -U_TIME_BITS -D_TIME_BITS=32 -D_FILE_OFFSET_BITS=32` 以及 `-static-libstdc++ -static-libgcc`。严禁将 64 位 `time_t` 符号（如 `__stat64_time64`、`__clock_gettime64`）或 `GLIBC_2.34+` 依赖编入最终的 `.so` 中。

## 2. 防变砖核心安全红线
1. **绝对禁止修改 `os.bin`**：内核与底层启动分区镜像必须保持原厂原封不动，仅允许修改和重打包 `app-pkg.bin` 与 `svp.bin`。
2. **严格保持归档格式与属主权限**：
   - `app-pkg.bin` 与 `svp.bin` 必须使用 GNU tar 格式、强制 `root` 属主（`--format=gnu --owner=0 --group=0`）并保留 `./` 路径前缀打包。
   - 每次修改后必须重新生成对应的 `.md5` 校验文件（`md5sum <file> > <file>.md5`）。
3. **禁止直接打开 `/dev/mcu_spi`**：车机后台 `devicemgr` 进程独占 `/dev/mcu_spi` 的 `SIGIO` 中断。所有发送给 MCU/HUD 的指令必须通过 `libremote.so.1.0.0` 的 `SVPRmtAdapter::SendCommand` 发送。
4. **禁止向车机内部存储或 `/tmp` 写日志**：`UsbLogger` 仅允许在检测到外接 U 盘（`/media/usb0`、`/media/usb1`、`/mnt/usb`）挂载时写入日志，避免写满存储导致系统崩溃。
5. **德赛西威 Manifest 2.0 特殊规范**：
   - 必须保留原厂清单中的拼写 `<infomation>`（少一个字母 `r`），不可擅自改为 `<information>`。
   - `<exec></exec>` 标签绝对不能留空，必须指向包内真实存在的可执行文件（如 `bin/dummy.sh`）。

## 3. 逆向协议参考速查
- **iAP2 握手能力注入（目标进程：`ipodservice`）**：
  - 劫持 `libiAP2.so.1.0.0` 导出的 `MsgTab_PutIdentifers(uint8_t* dst_buf, uint16_t param_id, void* msg_table)`。
  - 当 `param_id == 1`（`MessagesReceivedFromDevice`）时，在参数末尾追加 `0x80, 0x58`（`RouteGuidanceUpdate`）和 `0x80, 0x59`（`RouteGuidanceManeuverUpdate`），并同步更新 `dst_buf[0..1]` 处的 2 字节大端 TLV 长度。
- **iAP2 导航数据监听（`read()` 钩子）**：
  - 匹配 `0x40 0x40` 开头的 iAP2 Control Session 报文。
  - `0x8058`：`Param 1` 为导航引导状态（`0`=结束，`1`=导航中）；`Param 4` 为 `uint32_t` 大端序剩余距离（单位：米）。
  - `0x8059`：`Param 2` 为 `uint8_t` 苹果标准转向动作枚举（`maneuverType`）。
- **原厂 HUD 控制指令（`SVPRmtAdapter::SendCommand`）**：
  - `0x7262`：初始化/激活 HUD 导航通道（`len=1`，`data[0]=0x00`）。
  - `0x725C`：设置转向箭头图标（`len=1`，`data[0]=mazda_icon_id`）。
  - `0x725D`：设置或隐藏车道线（`len=8`，全 `0` 为隐藏）。
  - `0x725E`：设置路口剩余距离（`len=2`，`uint16_t` 小端序，单位：米）。

## 4. 修改后的编译与打包自检清单
1. 运行 `arm-linux-gnueabihf-readelf -V libiap2_hud_hook.so | grep GLIBC_`，确认最高依赖版本不超过 `GLIBC_2.21`。
2. 检查 `svp/etc/func_startstop.sh`，确保 `LD_PRELOAD` 仅包裹 `ipodservice`、带有 `[ -f ... ]` 文件存在性保护，且启动后立即执行 `unset LD_PRELOAD`。
3. 核对 `app-pkg/install.lst`，确保 `sv.g5.j71r.update-1.0.0.pkg` 始终位于首个有效安装项位置。
