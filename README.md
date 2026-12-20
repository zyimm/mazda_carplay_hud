# Mazda Desay SV G5 CarPlay-HUD Bridge (`KD5J-31-042`)

针对国产马自达悦联（德赛西威 Desay SV G5 平台，TI DRA7xx Cortex-A15，固件版本 `KD5J-31-042`）的 **Apple CarPlay 导航投屏原车HUD **。

通过 `LD_PRELOAD` 动态库注入，在不修改任何原厂二进制库下，拦截并扩展车机 iAP2 协议握手能力，将高德/百度/苹果地图的 CarPlay 实时转向箭头与剩余距离转发至马自达原车挡风玻璃 HUD。

> ⚠️ **警告：** 重要提示！！！


<div style="color:red;">本项目仅通过19款长安生产的cx5（悦联版本为KD5J-31-042）进行测试过，其他车型和版本未进行测试，请勿使用！本项目目前仅为学习测试用，不对任何人使用本项目造成的损失负责！！！</div>



---

## 1. 核心原理与逆向发现

原厂固件默认未在 iAP2 握手中声明路径引导（Route Guidance）支持。本项目通过逆向固件核心组件打通了端到端链路：

```text
[iPhone CarPlay (高德/百度/苹果地图)]
       │
       ├─ 1. 握手阶段: 拦截 libiAP2.so 的 MsgTab_PutIdentifers(param_id=1)
       │    自动注入 0x8058 (RouteGuidanceUpdate) 与 0x8059 (RouteGuidanceManeuverUpdate)
       │
       ├─ 2. 导航阶段: 劫持 ipodservice 的 read() 系统调用
       │    解析 iPhone 主动下发的 iAP2 Control Session (0x4040) 结构化 TLV 报文
       │
       ▼
[libiap2_hud_hook.so (LD_PRELOAD 注入 ipodservice)]
       │ 调用逆向出的德赛西威 SVPRmtAdapter::SendCommand(cmd_id, SVPRmtParameter*)
       ▼
[devicemgr 守护进程 -> /dev/mcu_spi -> 车身 CAN 总线 -> 马自达原车 HUD]
```

### 关键逆向参数表（已验证）

| 模块 / 符号 | 地址 / 标识符 | 功能说明 |
| :--- | :--- | :--- |
| `libiAP2.so.1.0.0` -> `MsgTab_PutIdentifers` | `0x0003f74c` / `0x0003f768` | 构造 `0x1D01` 识别包中的消息列表；劫持 `param_id == 1` 追加 `0x8058`、`0x8059` |
| `libremote.so.1.0.0` -> `SVPRmtAdapter::SendCommand` | `0x0000173c` | 向 `devicemgr` 发送 MCU 控制指令（内部通过 `/dev/mcu_spi` 通信） |
| `CMD_HUD_ARRAW` | `0x725C` | 控制原车 HUD 转向箭头图标（1 字节 `uint8_t`） |
| `CMD_HUD_LANE` | `0x725D` | 控制原车 HUD 车道线显示（8 字节数组，全 `0` 为隐藏） |
| `CMD_HUD_DISTANCE` | `0x725E` | 控制原车 HUD 路口距离（2 字节 `uint16_t` 小端序，单位：米） |
| `CMD_HUD_INIT` | `0x7262` | 初始化/激活原车 HUD 导航显示通道（1 字节 `0x00`） |

---

## 2. 项目目录结构

```text
mazda_carplay_hud/
├── README.md                # 项目说明与逆向技术文档
├── SKILL.md                 # AI 辅助开发规范技能文件
├── Makefile                 # 交叉编译配置（适配 Ubuntu 26.04 + ARMv7 硬浮点）
├── manifest.xml             # 对齐官方 Desay SV App Manifest 2.0 规范
├── build_and_pack.sh        # 一键编译、生成独立 .pkg 包并安全重打包镜像
└── src/
    ├── usb_logger.h         # 仅在插有 U 盘时写日志，杜绝写满车机内部存储
    ├── mazda_hud_rmt.h      # SVPRmtAdapter 封装与 0x725C/0x725E/0x7262 发送接口
    ├── iap2_nav_parser.h    # iAP2 0x8058 (距离) & 0x8059 (转向) TLV 结构化解析器
    └── iap2_hook_main.cpp   # LD_PRELOAD 入口（进程门控 + 崩溃自愈 + 协议劫持）
```

---

## 3. 编译与打包

### 前置依赖
```bash
sudo apt update && sudo apt install -y build-essential g++-arm-linux-gnueabihf
```

### 一键编译与打包
1. 确认 `Makefile` 和 `build_and_pack.sh` 中的 `FW_DIR` / `SVP_LIB_DIR` 指向本地解压的固件目录（如 `KD5J-31-042.1__20200410`）。需要在 Makefile 和build_and_pack.sh 根据实际情况修改。
2. 执行打包脚本：
   ```bash
   chmod +x build_and_pack.sh
   ./build_and_pack.sh
   ```
3. 脚本会自动完成以下操作：
   * 交叉编译并 `strip` 生成 `libiap2_hud_hook.so`（强制锁定 32 位 `time_t` 与低版本 GLIBC ABI）。
   * 打包独立安装包 `sv.g5.j71r.carplayhud-1.0.0.pkg` 并写入 `app-pkg.bin` 与 `install.lst`。
   * 首次运行时自动备份原厂镜像（`*.orig`），并在 `svp/etc/func_startstop.sh` 中为 `ipodservice` 注入条件 `LD_PRELOAD`。
   * 使用 `--format=gnu --owner=0 --group=0` 重新封装 `app-pkg.bin` 和 `svp.bin` 并生成对应的 `.md5` 文件。

---

## 4. 防变砖安全设计 & 刷机指南

### 核心安全保障
1. **绝不触碰 `os.bin`**：内核与底层引导分区保持原厂原封不动，即使应用层出现任何异常，系统底层和升级界面依然完好。
2. **条件注入与物理隔离**：钩子库以独立包形式安装在 `/svp/app/sv.g5.j71r.carplayhud/`；`func_startstop.sh` 仅在检测到该 `.so` 文件存在时才导出 `LD_PRELOAD`，并在拉起进程后立即 `unset`。
3. **进程门控与崩溃保护**：`OnLibraryLoad` 严格校验 `/proc/self/comm == "ipodservice"`，避免任何子进程误加载；内置 `SIGSEGV`/`SIGABRT` 捕获器。
4. **零内部存储占用**：`UsbLogger` 仅在检测到 `/media/usb0`、`/media/usb1` 或 `/mnt/usb` 存在时才输出 `carplay_hud_hook.log`。

### 实车刷机步骤（工厂模式 99）
1. 准备一个 **FAT32** 格式的空白 U 盘。
2. 将固件根目录下的 **7 组 `.bin` 与 `.md5` 文件**（共 14 个文件，**切勿拷贝 `.orig` 备份文件和解压目录**）直接复制到 U 盘根目录。
3. 启动车辆发动机（保证全程不断电），插入 U 盘。
4. 进入悦联工厂诊断模式（Music（音乐） + Favorite（收藏） + Mute / Audio Off（静音），一起按住 3～5 秒），输入代码 **`99`** 并确认执行。
5. 等待 `sv.g5.j71r.update` 校验 MD5 并增量更新 `app-pkg.bin` 与 `svp.bin`，系统自动重启回到主菜单即完成。

---

## 5. 后续校准与扩展方向
* **图标映射表微调**：实车导航测试时，对照 U 盘日志中的 `AppleType -> MazdaIcon` 输出，在 `src/iap2_nav_parser.h` 的 `MapAppleManeuverToMazda()` 中微调各枚举值对应的马自达原厂图标编号。
* **支持路名显示（可选）**：可在 `0x8059` 报文解析中提取 `Parameter ID = 0x0001`（`ManeuverDescription` / 道路名称 UTF-8 字符串），进一步研究 `SVPCanService` 是否有对应的字符串推送接口。
