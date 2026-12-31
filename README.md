# MBPId

Deep Rock Galactic 的本地 UI 增强 mod（UE4SS C++）：在服务器列表标记你已屏蔽的房主，在房内把被屏蔽玩家的名字标红，在 ESC 玩家列表的每张卡片上添加「主页」按钮，在 ESC 菜单提供「上局玩家信息」入口与玩家列表弹窗，并在进入空间站时检查 GitHub 上是否有新版本（每 24 小时最多检查一轮，有新版本时只在聊天窗口提示）。所有界面文案支持游戏自带的 17 种语言。

> **English summary**: MBPId is a client-side UE4SS C++ mod for Deep Rock Galactic. It marks lobbies hosted by blocked Steam users, colors blocked teammates' names, adds a Profile button to ESC player-list cards, and provides a localized "Last Match Players" button and window in the ESC menu. It checks GitHub Releases for a newer version at most once per 24 hours when entering the Space Rig and, if one exists, posts a single localized chat notice. It reads Steam's ignored/blocked list live, localizes all of its own UI into the game's 17 supported languages, and never modifies game assets or gameplay.

---

## 功能

- **服务器列表标记**：只对房主 SteamID64 命中你 Steam 屏蔽/忽略列表的房间，在地区后面插入独立的红色 `[已屏蔽玩家]` 标签（按游戏语言本地化）。
- **房内红名**：命中屏蔽名单的队友名字显示为红色，覆盖三处原生名字控件：
  - 游戏内左侧队友列表 `HUD_TeamDisplay_SmallItem.PlayerName`
  - 左下角本地玩家信息 `HUD_PlayerName_Label.DATA_PlayerName`
  - 空间站 / 选人 / 配装队友列表 `ITEM_SpaceRig_TeamMember.TXT_PlayerName`
- **ESC 玩家列表「主页」按钮**：自己与队友的卡片上都有，点击打开该玩家的资料页。`profile_button.txt` 可配置点击动作、放置位置、位置偏移、字号、最小宽度与高度。
- **ESC「上局玩家信息」**：入口按钮位于 ESC 菜单右上角、紧邻「解散队伍」左侧，可通过 `profile_button.txt` 中的 `last_match_offset_x` / `last_match_offset_y` 单独微调位置（默认 `0,0` 即当前默认位置，不影响主页按钮）。
  - 点击打开「上局玩家信息」弹窗，每名玩家一行，显示房主标签、用户名、职业、账号等级与个人「主页」按钮；被屏蔽玩家名字显示为红色，支持超过 4 人的房间。
  - 只保留最近一局并持久化保存，重启游戏后仍可查看；进入新一局时仍显示上一局，直到本局结束才覆盖。仅当从未记录过上一局时，窗口才读取当前本人的 `PlayerState` 显示一行信息用于验证。
  - 任务进行中把本局见过的玩家累积到 `last_match_live.txt`；正常完成、主动退出或被踢时立即用本局名单覆盖上一局并删除 live 快照；若游戏在任务中直接退出，下次启动会把 live 快照提升为上一局。
  - 右上角 `X` 或按 `ESC` 关闭窗口。
- **实时 Steam 屏蔽名单**：在游戏进程内直接调用 Steamworks `ISteamFriends`，枚举 `k_EFriendFlagIgnored`（忽略）与 `k_EFriendFlagBlocked`（屏蔽）名单；刷新间隔 2 秒，界面在下一次扫描（红名约 2 秒、服务器列表约 3 秒）或打开上局窗口时更新。
- **多语言 UI**：根据 `GameUserSettings.ini` 的 `[Internationalization]` 自动切换文案，支持 DRG 的 17 种界面语言，未知语言回退英文。服务器标签、卡片「主页」按钮以及「上局玩家信息」的入口/标题/房主/等级/职业等全部本地化；详见 [`docs/TRANSLATIONS.md`](docs/TRANSLATIONS.md)。
- **新版本提示（仅提示）**：默认开启；进入空间站且距上次实际检查满 24 小时时，检查 GitHub Releases 的最新正式版；有更高版本时聊天窗口只显示一条来自 `MBPId` 的提示，含新版本号、当前版本号和发布页 URL。没有新版本、仍在 24 小时冷却内或请求失败时都不显示内容；不自动下载、安装或打开浏览器。可在 `data/update_config.txt` 中写 `enabled=0` 关闭更新检查，详见下文。
- **纯客户端**：不改玩法、不改游戏资源、不踢人。mod 自身直接发起的 HTTP 请求只有每 24 小时最多一轮的 GitHub 更新检查（匿名 GET，不携带 SteamID 或玩家名）；新版本提示通过游戏正常聊天通道发出；个人「主页」按钮仅在点击时调用游戏 / Steam 接口或系统浏览器打开资料页。

---

## 示例

### 服务器列表：已屏蔽房主标记

![服务器列表中的已屏蔽玩家标记](示例1.webp)

### 房内：被屏蔽队友红名

![房内被屏蔽玩家的名字显示为红色](示例2.webp)

### 空间站选人：被屏蔽队友红名

![空间站选人界面里被屏蔽玩家的名字显示为红色](示例3.webp)

### ESC 玩家列表：主页按钮

![ESC 玩家列表卡片上的主页按钮](示例4.webp)

### ESC「上局玩家信息」：入口按钮与玩家列表弹窗

![ESC 菜单右上角的上局玩家信息按钮，以及列出房主、职业、账号等级和被屏蔽玩家红名的弹窗](示例5.webp)

---

## 工作原理

MBPId 是一个 UE4SS C++ mod（编译产物 `MBPId.dll`，部署时改名为 `main.dll`）：

1. 通过反射读取服务器列表行 `ITM_ServerList_Entry_C.Session`，调用游戏自己的 `SessionHandling:FSDGetHostUserID` 获取房主 SteamID64；在 `TXT_Region` 后插入独立的 `MBPId` 红色 `TextBlock`，不修改游戏原文本。
2. 调用游戏进程内 `steam_api64.dll` 导出的 `ISteamFriends` / `ISteamUser` 接口，实时读取忽略/屏蔽名单与本地 SteamID64；Steam 接口尚未就绪时名单暂时为空，就绪后自动加载。
3. 「上局玩家信息」通过反射读取 `PlayerState` 的 `UniqueId`、`PlayerNamePrivate`、`SelectedCharacter` / `PawnPrivate`、`SaveGameStateComponent.PlayerProgress.PlayerRank`、`bIsServer`，按任务 `PlayerState` 类的出现与消失识别开局/收口，并用 `FWeakObjectPtr`、显式互斥锁与文件原子替换维护状态和持久化。
4. 只新增自有 UMG 控件（`TextBlock`、`Border`、`SizeBox`、`HorizontalBox` / `VerticalBox`、`Basic_ButtonCutCorner` 等）；顶栏入口按钮通过调整子控件顺序/内边距插入，并可用 `RenderTransform` 平移。绝不改写游戏原有文本、资产或玩法数据。
5. 更新检查在独立后台线程用 WinHTTP 请求 GitHub Releases API；只在游戏线程检测进入空间站、读取结果和发送聊天消息，不阻塞大厅、不在游戏线程做网络 I/O。

> 线程模型：UE4SS 的 `on_update()` 运行在 UE4SS 自己的事件循环线程，不是游戏线程。MBPId 在 `on_update()` 中只补装/检查游戏线程 hook；周期性 UObject/UMG 工作统一在 `UEngine::Tick` post 回调（`EngineTick`，回退 `GameViewportClientTick` / `ProcessEvent`）中执行，`PreConstruct` / `Click` 等 UFunction hook 回调也由游戏线程触发，避免和游戏线程销毁控件竞争。更新检查的后台线程不碰任何 UObject，结果经互斥/原子变量交回游戏线程。

---

## 更新检查

- **开关**：在 `data/update_config.txt` 写 `enabled=1` 开启、`enabled=0` 关闭（也接受 `true/false`、`on/off`、`yes/no`，不区分大小写）；文件或该键缺失时默认开启。非法值回退为开启并写一条日志。修改后重启游戏生效；关闭后不检测空间站、不启动检查线程、不发 GitHub 请求、不显示任何更新或调试提示，也不改写 `update_state.txt` / `update_status.txt`（已有冷却时间保留，重新开启后继续生效）。示例见 [`data/update_config.example.txt`](data/update_config.example.txt)。
- **触发**：启动游戏后，每次进入空间站时检查距上次实际发起尝试是否满 24 小时；未满则完全不发请求。标题界面、任务中或在大厅内停留都不会触发。
- **请求**：`GET https://api.github.com/repos/sink-er/Mark-blocked-players/releases/latest`。使用 WinHTTP 的 `AUTOMATIC_PROXY` 遵循 Windows 系统代理设置（全局 VPN / TUN 模式也会自然生效），只加速 Steam 域名或 Steam 进程的加速器不会代理它；TLS 使用系统证书校验，没有关闭校验的开关。
- **超时与重试**：WinHTTP 解析/连接/发送各 3 秒、接收数据 5 秒，并单独设置 `WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT=5000`（不设置时系统默认 90 秒）。HTTP 使用异步 WinHTTP，每次尝试另有 **15 秒硬性总上限**（覆盖代理探测、解析、连接、TLS、等待响应头和读取响应体）；到时会取消该次请求并按可重试的网络失败处理。响应体上限 64 KiB。网络错误、超时、连接被重置、HTTP 5xx 属于可重试，失败后等约 5 秒再试，一轮最多尝试 3 次；HTTP 403/429 等 4xx、证书/安全错误、无效 JSON 或不合法 tag 不重试。手动卸载/退出时若后台请求仍在进行会立即取消并回收，不会等待完整的 15 秒。
- **24 小时冷却**：在第一次请求前先把当前 UTC 时间写入 `data/update_state.txt`（临时文件 + 原子替换）。本轮成功或三次都失败后，接下来 24 小时都不再请求；失败同样占一次。重启游戏不会清零冷却。若状态文件写不进去，本轮直接跳过检查，不会无冷却地重试。
- **版本判定**：GitHub `/releases/latest` 返回的最新非草稿、非预发布版本，其 `tag_name` 必须是可带 `v`/`V` 前缀的 2–4 段数字（如 `v0.3`、`v0.3.1`、`v0.3.1.2`），不接受 `v0.3.0-beta`、`release-0.3`、前导零或非数字。只有远端版本严格高于编译期版本 `MBPID_VERSION`（当前 `0.3.0`）才提示；同版本、更旧版本、缺少 `tag_name` 或格式异常都会被当作无效/无需提示，不崩溃也不显示。
- **提示内容与方式**：通过游戏自己的 `FSDPlayerController.Server_NewMessage` 发送，Sender 为 `MBPId`、SenderType 为 `Modder`，文本按当前游戏语言从 17 种模板中取用，只包含最新版本号、当前版本号和固定发布页 URL，不直接显示 release notes 或其他远端文本。以简体中文为例：

  ```text
  MBPId 发现新版本 v0.4.0（当前 v0.3.0），请前往 https://github.com/sink-er/Mark-blocked-players/releases/latest 手动更新。
  ```

  URL 是普通聊天文本，是否可点击取决于游戏聊天控件，不会自动打开浏览器。发送走正常聊天通道，因此检查期间若已有其他玩家进入大厅，他们也会看到这条消息；启动后第一次进入自己的空间站时通常只有自己。
- **状态快照**：每轮开始时把 `data/update_status.txt` 覆盖为 `result=checking`，结束时再覆盖为最终结果。这是固定字段、最多 512 字节的文件，从不追加；字段包括 `last_attempt_utc`、`finished_utc`、`result`（`checking` / `update_available` / `up_to_date` / `failed`）、`attempts`、`latest_version`、`http_status`、`win_error`、`error_kind`（`none` / `http` / `winhttp` / `invalid_json` / `invalid_tag` / `config` / `internal`）和经过清理截断的 `detail`。它只在本机，不会上传。
- **调试开关**：默认失败只记录日志和状态文件。若存在 `data/update_debug.txt`（空文件即可，不读取内容），最终失败会在聊天窗口额外提示一次，例如 `MBPId 更新检查失败：HTTP 403（已停止重试，详情见 UE4SS.log）`；删除该文件即恢复静默。它不会在每次重试时刷屏，也不会对“没有新版本”发提示。
- **不做什么**：只提示，不下载、不安装、不改文件、不自动更新；默认没有新版本、冷却中或失败时不弹窗、不在聊天窗口输出任何说明，只在本地日志和状态文件记录。
- **发版**：只需同步更新 `CMakeLists.txt` 中的 `MBPID_VERSION` 和 GitHub 正式 Release 的 tag（建议 `vX.Y.Z`）；不需要维护静态清单或其它版本源。测试版本检查时不要把测试号发布到 GitHub。

---

## 环境要求

| 项       | 要求                                                                                       |
| ------- | ---------------------------------------------------------------------------------------- |
| 游戏      | Deep Rock Galactic Ver.1.40                                                              |
| Mod 加载器 | [RE-UE4SS](https://github.com/UE4SS-RE/RE-UE4SS) 4.0.0                                   |
| 编译      | Visual Studio 2022（MSVC 14.44 测试）、CMake 3.22+、Rust stable（RE-UE4SS 的 `patternsleuth` 依赖） |
| 系统      | Windows 10/11 x64                                                                        |
| 运行      | Steam 客户端在线；游戏目录含 `steam_api64.dll`                                                      |

RE-UE4SS 使用 CMake `FetchContent` 拉取部分第三方依赖，首次配置需要网络；请使用 `git clone --recursive` 获取 RE-UE4SS 及其子模块。

本仓库**不包含** UE4SS、Unreal Engine 头文件、游戏资源或 `steam_api64.dll`，请自行获取并遵守各自的许可证。

---

## 从源码构建

### 目录布局

```text
<workspace>/
├─ RE-UE4SS/          # git clone --recursive
└─ MBPId/             # 本仓库
   ├─ CMakeLists.txt
   ├─ README.md
   ├─ LICENSE / THIRD_PARTY_NOTICES.md
   ├─ 示例1.webp … 示例5.webp
   ├─ data/profile_button.example.txt
   ├─ data/update_config.example.txt
   ├─ docs/TRANSLATIONS.md
   └─ src/            # 按功能模块拆分，见下表
```

源码按功能模块组织，每个模块一对 `.hpp` / `.cpp`，由 `CMakeLists.txt` 编入同一个 DLL：

| 模块 | 职责 |
|---|---|
| `src/dllmain.cpp` | 只做装配 + 游戏线程调度：3 秒玩家/服务器扫描，2 秒红名扫描，200ms 卡片/上局状态轮询与 hook 补装（点击由切角按钮 hook 即时分发），60 秒性能日志（含 `card` / `lastMatch` 分项） |
| `src/common` | 路径推导、UTF-8/UTF-16 字符串转换、日志、UObject 弱引用安全访问、UMG 反射小工具 |
| `src/blocklist` | Steam 屏蔽/忽略名单：实时枚举 + 2 秒节流 + 本地 SteamID64 缓存 |
| `src/ui_strings` | 读取 `GameUserSettings.ini`，提供 17 种语言的服务器标签、按钮、上局窗口标题/房主/等级/职业文案 |
| `src/players` | 扫描 `PlayerState` → `data/players.txt`，维护玩家名 → SteamID64 反查映射 |
| `src/names` | 三处名字控件的红名 / 恢复原色 → `data/names.txt` |
| `src/server_list` | 服务器列表行房主解析与 `[已屏蔽玩家]` 标签维护 → `data/rows.txt` |
| `src/card_panel` | ESC 玩家列表卡片「主页」按钮（事件驱动 + 200ms 游戏线程落地）；解析 `profile_button.txt` |
| `src/profile_common` | 公共按钮 / URL / UMG 反射 / 切角按钮点击分发工具（原 `profile_legacy`，旧轮询实现早已清理），由 `card_panel` 与 `last_match` 复用 |
| `src/last_match` | 「上局玩家信息」：任务生命周期记录、`last_match_saved.txt` / `last_match_live.txt` 持久化、ESC 顶栏入口按钮、玩家列表弹窗与点击处理 |
| `src/update_check` | 进入空间站时调度更新检查：24 小时冷却、后台线程、重试、向 `FSDPlayerController.Server_NewMessage` 提交聊天提示 |
| `src/update_http` | 异步 WinHTTP 客户端：自动系统代理、证书校验、15 秒总超时、可取消、响应大小上限、错误是否可重试 |
| `src/update_logic` | 无游戏/网络依赖的纯逻辑：版本解析与比较、GitHub `tag_name` 提取、状态文件与 24 小时冷却、HTTP 状态重试判断 |
| `src/update_file_io` | 固定上限的普通文件读取（区分缺失/读取失败），供配置和冷却状态使用；带真实临时文件测试 |

把本仓库和 `RE-UE4SS` 放在同一级目录即可；也可以在配置时通过 `UE4SS_SOURCE_DIR` 指向任意位置的 RE-UE4SS。

### 配置与编译

```powershell
cd <workspace>\MBPId
cmake -S . -B ..\build-mbpid -G "Visual Studio 17 2022" -A x64 `
      -DUE4SS_SOURCE_DIR=..\RE-UE4SS
cmake --build ..\build-mbpid --config Game__Shipping__Win64 --target MBPId
```

生成物在构建目录下，按配置查找 `MBPId.dll`，例如：

```text
..\build-mbpid\MBPId\Game__Shipping__Win64\MBPId.dll
```

建议把构建目录放在源码树外（上面的 `..\build-mbpid` 就是示例）。

### 运行更新逻辑测试

更新判定的纯逻辑有独立测试目标 `MBPIdUpdateLogicTests`，不需要启动游戏或访问网络：

```powershell
cmake --build ..\build-mbpid --config Game__Shipping__Win64 --target MBPIdUpdateLogicTests
..\build-mbpid\MBPId\Game__Shipping__Win64\MBPIdUpdateLogicTests.exe
```

覆盖版本号（含两至四段数字、前导 `v`、非法后缀）、`tag_name` JSON 提取、HTTP 状态是否重试、冷却状态解析、24 小时边界、`update_status.txt` 的转义/截断/512 字节上限、`update_config.txt` 的开关解析，以及真实临时文件上的读取（缺失、目录、空文件、恰好/超过上限、BOM 配置、BOM 状态）。`MBPID_BUILD_TESTS=OFF` 可关闭测试目标。

如果希望构建后自动复制到游戏目录，可额外传入（目标文件名必须是 `main.dll`，见下文安装步骤）：

```powershell
-DMBP_DEPLOY_DIR="D:\SteamLibrary\steamapps\common\Deep Rock Galactic\FSD\Binaries\Win64\ue4ss\Mods\MBPId\dlls"
```

### 作为 RE-UE4SS 的子目录构建

也可以把本仓库放到 `RE-UE4SS/cppmods/MBPId`，在 `RE-UE4SS/cppmods/CMakeLists.txt` 中加入：

```cmake
add_subdirectory("MBPId")
```

然后按 RE-UE4SS 的常规方式构建。

---

## 安装

1. 安装 [RE-UE4SS](https://github.com/UE4SS-RE/RE-UE4SS) 4.0.0 到：

   ```text
   <game>\FSD\Binaries\Win64\
   ```

   下载页：[RE-UE4SS Releases](https://github.com/UE4SS-RE/RE-UE4SS/releases)。确保存在 `dwmapi.dll` 和 `ue4ss\` 目录。

2. 创建 mod 目录：

   ```text
   <game>\FSD\Binaries\Win64\ue4ss\Mods\MBPId\dlls\
   <game>\FSD\Binaries\Win64\ue4ss\Mods\MBPId\data\
   ```

3. 把 `MBPId.dll` 复制并重命名为：

   ```text
   ...\ue4ss\Mods\MBPId\dlls\main.dll
   ```

4. 在 `...\ue4ss\Mods\mods.txt` 中加入：

   ```text
   MBPId : 1
   ```

5. （可选）把 [`data/profile_button.example.txt`](data/profile_button.example.txt) 复制为：

   ```text
   ...\ue4ss\Mods\MBPId\data\profile_button.txt
   ```

6. 启动游戏，检查 `...\ue4ss\UE4SS.log`：

   ```text
   [MBPId] constructed v0.3.0 (game-thread updates)
   [MBPId] UI language: [已屏蔽玩家] / 主页
   [MBPId] game-thread hook: EngineTick
   [MBPId] blocklist loaded: 154 ids (source=steam)
   ```

---

## 配置

### 更新检查开关（`data/update_config.txt`）

`data/update_config.txt` 是可选开关文件（修改后重启游戏生效，不需要重新编译）。文件不存在或没有 `enabled` 键时**默认开启**。可从 [`data/update_config.example.txt`](data/update_config.example.txt) 复制为 `data/update_config.txt`：

```ini
# 关闭 MBPId 的更新检查
enabled=0
```

`enabled` 接受 `1/0`、`true/false`、`on/off`、`yes/no`（不区分大小写），也允许行尾 `#` 注释和文件开头的 UTF-8 BOM。`enabled=0` 时不会检查空间站、不会发任何 GitHub 请求，也不会有更新提示或调试失败提示；不删除已有的 `update_state.txt` / `update_status.txt`。值非法时回退为开启，并在 `UE4SS.log` 记一行 `[MBPId] update check config: invalid enabled value, defaulting to enabled`；文件存在但无法读取或超过 4096 字节时也按默认开启并记录 `cannot read data/update_config.txt ...`。关闭生效时启动日志有 `[MBPId] update check disabled by data/update_config.txt`。

### 按钮参数（`data/profile_button.txt`）

`data/profile_button.txt` 为可选配置文件（修改后重启游戏生效，不需要重新编译）。文件不存在或缺少某个键时使用默认值。配置解析结果会写入 `data/profile_diag.txt` 的 `config:` 行；**两组按钮的参数互相独立**。

### 主页按钮（ESC 玩家列表卡片）

| 键           | 默认           | 说明                                            |
| ----------- | ------------ | --------------------------------------------- |
| `action`    | `overlay`    | `overlay` 游戏内资料 / Steam 叠加界面；`browser` 系统浏览器打开 Steam 社区主页；`both` 两者都尝试 |
| `placement` | `bottomleft` | `bottomleft` 头像下方 / `infobox` 弹药血量下方 / `ranks` 名字职业行右端 / `canvas` 名字行下方 |
| `offset_x`  | `0`          | 相对该放置方式内置原点的 Slate 设计单位偏移，正数向右；默认 0 即当前默认位置；合法范围 `-4096` 到 `4096`，越界/NaN 回退 `0` |
| `offset_y`  | `0`          | 相对该放置方式内置原点的 Slate 设计单位偏移，正数向下；默认 0 即当前默认位置；合法范围 `-4096` 到 `4096`，越界/NaN 回退 `0` |
| `font`      | `12`         | 按钮字号（6–20，越界回退 12） |
| `width`     | `50`         | 最小宽度（0–240，越界回退 50）；`0` 表示按文字自适应 |
| `height`    | `20`         | 按钮高度（12–40，越界回退 20） |

`offset_x` / `offset_y` **只作用于主页按钮**，不会移动「上局玩家信息」顶栏按钮。

### 「上局玩家信息」按钮（ESC 右上角顶栏）

| 键                    | 默认  | 说明                                                                 |
| --------------------- | ----- | -------------------------------------------------------------------- |
| `last_match_offset_x` | `0`   | 仅该按钮：相对默认位置（紧邻「解散队伍」左侧）的 Slate 设计单位偏移，正数向右；默认 0 即当前游戏内位置 |
| `last_match_offset_y` | `0`   | 仅该按钮：相对默认位置的 Slate 设计单位偏移，正数向下；默认 0 即当前游戏内位置 |

- 这两项与主页按钮的 `offset_x` / `offset_y` 完全独立，也不会影响顶栏其他按钮的排版；偏移通过 UMG `RenderTransform.Translation` 实现，只移动该按钮自身的显示与点击区域。
- 仅支持位置偏移；该按钮的宽度按当前语言文案自动估算，字号/高度固定与游戏原生顶栏按钮风格一致，不读取 `placement` / `action` / `font` / `width` / `height`。
- 合法范围为 `-4096` 到 `4096`，超出范围、NaN 或非数字会回退为 `0`。

示例：

```ini
# 主页按钮：卡片左下默认位置向右 10、向上 5
offset_x=10
offset_y=-5

# 上局玩家信息按钮：从「解散队伍」左侧默认位置向右 20、向下 5
last_match_offset_x=20
last_match_offset_y=5
```

> 主页按钮的 `action` 只控制 ESC 玩家列表卡片上的「主页」按钮；「上局玩家信息」弹窗内每行的「主页」按钮固定优先调用 Steam 游戏内叠加资料页，接口不可用时回退系统浏览器。

---

## 数据与诊断文件

目录：`...\ue4ss\Mods\MBPId\data\`。这些文件仅用于本地运行与诊断，可能包含 SteamID 和玩家名，不会上传。

| 文件                   | 用途                              |
| -------------------- | ------------------------------- |
| `players.txt`        | 当前各 `PlayerState` 的 SteamID64 与玩家名 |
| `rows.txt`           | 服务器列表每行：房名、地区、房主 ID、是否命中、父容器/控件类/Session 诊断信息 |
| `names.txt`          | 三处名字控件的匹配结果：控件类、控件 PlayerState ID、名字反查 ID、显示文本、是否命中 |
| `profile_diag.txt`   | `profile_button.txt` 解析结果（含 `lastMatchOffset`）、主页按钮 hook/创建/定位/点击诊断 |
| `profile_button.txt` | 可选配置：主页按钮参数 + 「上局玩家信息」按钮偏移 |
| `last_match.txt`     | 任务状态与名单诊断、`last_match_saved.txt` 收口记录、弹窗入口注入/偏移/开关诊断（启动时重置，之后追加） |
| `last_match_saved.txt` | 已收口的上一局名单（仅保留最近一局，按 `SteamID64 / 名字 / 职业 / 等级 / 是否房主` 转义保存，重启后恢复） |
| `last_match_live.txt` | 当前任务进行中的名单快照；正常收口后删除，任务中异常退出时下次启动提升为上一局 |
| `update_config.txt`  | 可选配置：`enabled=1/0` 开关更新检查，默认开启；可复制仓库中的 `data/update_config.example.txt` |
| `update_state.txt`   | 更新检查上次实际发起尝试的 UTC 时间（`last_attempt_utc`），24 小时冷却用；不含 SteamID 或玩家名。删除它可重置冷却，下次进入空间站重新检查 |
| `update_status.txt`  | 最近一轮更新检查的固定字段快照：尝试/完成时间、`result`、`attempts`、`latest_version`、`http_status`、`win_error`、`error_kind`、`detail`；每轮开始/结束覆盖，最多 512 字节，从不追加 |
| `update_debug.txt`   | 可选调试开关：文件存在（内容不读取）时，最终失败在聊天窗口提示一次；删除即恢复默认静默。可手动创建空文件 |

- 调试样式：在 `data\` 下放置空文件 `test_all_names.txt` 会强制把所有找到的名字控件涂红（`names.txt` 状态列为 `TEST_ALL`），删除后下一次扫描恢复原色；仅用于检查红名样式。
- 持久化写入使用临时文件 + `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)` 原子替换；`last_match_live.txt` 只在名单发生变化时写入。
- 增长边界：`last_match.txt`、`profile_diag.txt` 在每次启动时重置再追加；`rows.txt`、`names.txt`、`players.txt` 是覆盖写；`update_state.txt` 固定几行且原子替换，`update_status.txt` 固定字段且最多 512 字节，两者都从不追加。UE4SS 的 `UE4SS.log` 由 UE4SS 在每次启动时重建（`NewFileDevice`），其中的性能日志每 60 秒一条、30 分钟约 30 条；但**单次运行期间** `UE4SS.log` 与事件型诊断文件只追加、没有大小轮转，极长时间不退出且事件很多时可能变大，重开游戏即清空。更新检查一轮最多写约 8 行日志，冷却期不写检查日志。

---

## 多语言

支持游戏自带的 17 种界面语言：

English、Français、Deutsch、Español (España)、Español (Latinoamérica)、Polski、Português (Brasil)、Русский、简体中文、繁體中文、Українська、Italiano、日本語、한국어、Türkçe、Magyar、Română。

语言读自游戏配置（依次尝试 `WindowsNoEditor`、`Windows` 子目录；读取 `Language=`，也兼容 `Locale=`，语言码值不区分大小写）：

```text
<game>\FSD\Saved\Config\WindowsNoEditor\GameUserSettings.ini
[Internationalization]
Language=...
```

语言切换后需重启游戏生效。未知语言回退英文；`zh-Hans`/`zh-CN`、`zh-Hant`/`zh-TW`、`pt-*`、`es-*` 等区域写法会归一化到对应语言码。

### 「上局玩家信息」多语言覆盖

**已确认全部支持 17 种语言，无硬编码界面文案**：相关可见文本统一来自 `UiStrings`（`src/ui_strings.cpp`），包括：

- ESC 顶栏入口按钮（`last_match_button`）与弹窗标题（`last_match_title`）
- 弹窗内房主标签（`host_tag`）、等级前缀（`level_prefix`）
- 四个职业名（`roles`：Scout / Engineer / Driller / Gunner）
- 弹窗每行的「主页」按钮（复用 `profile_button`）

其中 `X`（关闭按钮）、未知职业的 `—`、无等级时的 `-` 是语言无关符号，不做翻译。逐语言完整对照见 [`docs/TRANSLATIONS.md`](docs/TRANSLATIONS.md)。

---

## 已知限制

- 服务器列表的 `[已屏蔽玩家]` 只标记**房主**；若被屏蔽玩家只是别人房间里的队友，该行不会出现标签。
- 红名只覆盖上述三个 HUD 名字控件；游戏原生的 ESC 玩家列表卡片、服务器列表里的玩家名不会变色（「上局玩家信息」弹窗内的名字会单独按名单标红）。
- 红名优先读取控件自己的 `PlayerState`；取不到时依赖 `players.txt` 的名字 → SteamID 映射反查，同名不同 ID 会按歧义处理而不会误标。
- 语言切换需要重启游戏。主页按钮的长语言标签若被固定宽度截断，可把 `profile_button.txt` 的 `width` 改为 `0` 让其自适应。
- 仅支持 Windows x64、Steam 版 Deep Rock Galactic；非 mod.io 发布。
- 「上局玩家信息」只保留最近一局。任务进行中按任务 `PlayerState` 类型（如 `BP_PlayerState_C`；空间站/标题界面的局外状态不计）累积本局见过的玩家，`IsInMission` 仅作补充；回到空间站/标题界面或出现局外 `PlayerState` 时立即收口覆盖上一局并删除 live 快照。支持超过 4 人，每名玩家一行。
- 上一局名单只包含具有 17 位 SteamID64 与用户名的玩家；机器人、缺少有效 ID 或名字的条目会被跳过。若同一局内发生房主迁移，先前房主的房主标记不会自动清除。
- 更新检查只在 GitHub API 可达时有效：不经过 Steam 代理通道，也不提供镜像/自建版本源。GitHub 被屏蔽、限流或返回无效内容时静默失败并进入 24 小时冷却，这类玩家收不到提示。
- 更新检查只认数字版本标签；如果新 Release 的 tag 是 `v0.3.0-beta` 之类的格式，会按“标签格式异常”处理并静默忽略。只有提示，没有自动下载或自动更新。
- 本地客户端 mod。使用前请自行评估联机房间的 mod 政策；作者不对账号或存档风险作保证。

---

## 已知不兼容：better-server-list-filters

与 [Better Server-List Filters](https://mod.io/g/drg/m/better-server-list-filters)（mod.io id `4825074`）同时启用时，服务器列表的 `[已屏蔽玩家]` 标签不显示；房内红名、ESC 卡片「主页」按钮和「上局玩家信息」不受影响，卸载对方后标签恢复。**需要该标签时请二选一。**

已确认原因：对方是重新编译的蓝图 mod，重写了整个服务器列表行控件蓝图 `ITM_ServerList_Entry`，把地区文本的显示从 `TXT_Region` 移走（游戏原版有 3 处按属性名寻址 `TXT_Region`，对方版本为 0 处；行内 WidgetTree 数量由 1 变为 2）。本 mod 在 `TXT_Region` 后插入的标签虽然写入成功、回读也正确，但对方版本已不再渲染该控件，因此无法通过本 mod 的配置绕过；同理，其他自定义服务器列表行行为的 mod 也可能与它冲突。

---

## 故障排查

| 现象                    | 检查                                                                                |
| --------------------- | --------------------------------------------------------------------------------- |
| 没有标签 / 红名             | `UE4SS.log` 是否有 `blocklist loaded ... source=steam`；`rows.txt` 的 `hostIds` 是否大于 0 |
| 日志始终没有 `blocklist loaded` | Steam API 未就绪或 `steam_api64.dll` 未加载；确认 Steam 在线并重启游戏 |
| 没有 `game-thread hook` | 看日志是否回退到 `GameViewportClientTick` / `ProcessEvent`；若都没有，附日志反馈 |
| 队友名字不红                | 看 `players.txt` 是否有该玩家 ID；看 `names.txt` 的控件 PlayerState / 反查 ID 列与状态列 |
| 主页按钮位置不对              | 调 `profile_button.txt` 的 `placement` / `offset_x` / `offset_y`；看 `profile_diag.txt` 的 `config:`、`look:`、`pos:` 行 |
| 「上局玩家信息」按钮位置不对       | 调 `last_match_offset_x` / `last_match_offset_y`（±4096，默认 0）；看 `profile_diag.txt` 的 `config: lastMatchOffset=...` 与 `last_match.txt` 的 `inject: last-match offset=...` |
| 上局玩家窗口 / 名单异常        | 看 `last_match.txt` 的状态与收口记录、`last_match_saved.txt` / `last_match_live.txt`，以及 `UE4SS.log` 中的 `PlayerStates=` 行 |
| 中文界面出现英文文案            | 检查 `GameUserSettings.ini` 的 `Language=` 是否能被识别；看 `UE4SS.log` 的 `[MBPId] UI language:` 行；修改后需重启游戏 |
| 没有更新提示               | 先看 `update_status.txt` 的 `result`、`error_kind`、`http_status`、`win_error`、`detail`；再看 `UE4SS.log` 是否有 `update check started`、`newer version ... available`、`update notice shown in chat`；`update_state.txt` 的 `last_attempt_utc` 未满 24 小时也会跳过；GitHub API 403/429 限流不会重试 |
| 更新检查失败但聊天没提示       | 默认失败只写 `update_status.txt` 和日志。创建空文件 `data\update_debug.txt` 后，下一次真正执行的检查（必要时先删除 `update_state.txt` 重置冷却）在三次重试都失败后会显示一条聊天提示；同一轮只提示一次 |
| 查看最近一次检查结果         | 打开 `data\update_status.txt`：`result=checking` 表示尚未结束或被中断，`update_available` / `up_to_date` 表示成功，`failed` 看 `error_kind`（`http` / `winhttp` / `invalid_json` / `invalid_tag` / `config` / `internal`）及 `detail` |
| 想重新验证更新检查           | 退出游戏后删除 `data/update_state.txt`，再启动进入空间站；不要通过改系统时间绕过冷却 |
| 想关闭更新检查              | 创建 `data/update_config.txt` 并写 `enabled=0`，重启游戏；启动日志应出现 `update check disabled by data/update_config.txt`；删除该文件或改为 `enabled=1` 即恢复开启 |
| 日志里出现标签格式异常         | 远端 Release 的 `tag_name` 不是 `vX.Y[.Z[.W]]` 形式的数字版本（例如带 `-beta`、无数字或类型错误）；属于预期静默忽略，修 tag 后下一轮检查才会识别 |
| 游戏内崩溃                 | 保留 `ue4ss\crash_*.dmp`、`FSD.log` 和 `UE4SS.log` 以便排查 |

---

## 许可证

本项目以 **GNU General Public License v3.0**（GPL-3.0-only）发布，见 [`LICENSE`](LICENSE) 与 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)。

- 本仓库只包含原创 mod 代码、文档和示例配置。
- [RE-UE4SS](https://github.com/UE4SS-RE/RE-UE4SS) 使用 MIT 许可证，与本项目兼容；本仓库不包含 RE-UE4SS 源码或二进制。
- 不包含 Unreal Engine 代码/头文件、Deep Rock Galactic 资源或 `steam_api64.dll`。
- Steamworks 接口由游戏 / Steam 客户端在运行时提供，本项目不重新分发 Valve 的 SDK。

GPL-3.0 与 UE4SS 的 MIT 许可证兼容；发布编译后的 DLL 时，请同时提供本仓库源码或明确的源码获取方式。

---

## 致谢

- [UE4SS / RE-UE4SS](https://github.com/UE4SS-RE/RE-UE4SS) — C++ modding API 与 hook 基础设施
- Deep Rock Galactic 社区 — UI 控件路径、资产结构与测试反馈
