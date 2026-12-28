# MBPId

Deep Rock Galactic 的本地 UI 增强 mod（UE4SS C++）：在服务器列表标记你已屏蔽的房主，在房内把被屏蔽玩家的名字标红，在 ESC 玩家列表的每张卡片上添加「主页」按钮，并在 ESC 菜单提供「上局玩家信息」入口与玩家列表弹窗。所有界面文案支持游戏自带的 17 种语言。

> **English summary**: MBPId is a client-side UE4SS C++ mod for Deep Rock Galactic. It marks lobbies hosted by blocked Steam users, colors blocked teammates' names, adds a Profile button to ESC player-list cards, and provides a localized "Last Match Players" button and window in the ESC menu. It reads Steam's ignored/blocked list live, localizes all of its own UI into the game's 17 supported languages, and never modifies game assets or gameplay.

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
- **纯客户端**：不改玩法、不改游戏资源、不踢人；mod 自身不发起网络请求，个人「主页」按钮仅在点击时调用游戏 / Steam 接口或系统浏览器打开资料页。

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
2. 调用游戏进程内 `steam_api64.dll` 导出的 `ISteamFriends` / `ISteamUser` 接口，实时读取忽略/屏蔽名单与本地 SteamID64；Steam 接口尚不可用时回退读取 `ignored.txt`。
3. 「上局玩家信息」通过反射读取 `PlayerState` 的 `UniqueId`、`PlayerNamePrivate`、`SelectedCharacter` / `PawnPrivate`、`SaveGameStateComponent.PlayerProgress.PlayerRank`、`bIsServer`，按任务 `PlayerState` 类的出现与消失识别开局/收口，并用 `FWeakObjectPtr`、显式互斥锁与文件原子替换维护状态和持久化。
4. 只新增自有 UMG 控件（`TextBlock`、`Border`、`SizeBox`、`HorizontalBox` / `VerticalBox`、`Basic_ButtonCutCorner` 等）；顶栏入口按钮通过调整子控件顺序/内边距插入，并可用 `RenderTransform` 平移。绝不改写游戏原有文本、资产或玩法数据。

> 线程模型：UE4SS 的 `on_update()` 运行在 UE4SS 自己的事件循环线程，不是游戏线程。MBPId 在 `on_update()` 中只补装/检查游戏线程 hook；周期性 UObject/UMG 工作统一在 `UEngine::Tick` post 回调（`EngineTick`，回退 `GameViewportClientTick` / `ProcessEvent`）中执行，`PreConstruct` / `Click` 等 UFunction hook 回调也由游戏线程触发，避免和游戏线程销毁控件竞争。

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
   ├─ docs/TRANSLATIONS.md
   └─ src/            # 按功能模块拆分，见下表
```

源码按功能模块组织，每个模块一对 `.hpp` / `.cpp`，由 `CMakeLists.txt` 编入同一个 DLL：

| 模块 | 职责 |
|---|---|
| `src/dllmain.cpp` | 只做装配 + 游戏线程调度：3 秒玩家/服务器扫描，2 秒红名扫描，200ms 卡片/上局状态轮询与 hook 补装（点击由切角按钮 hook 即时分发），60 秒性能日志（含 `card` / `lastMatch` 分项） |
| `src/common` | 路径推导、UTF-8/UTF-16 字符串转换、日志、UObject 弱引用安全访问、UMG 反射小工具 |
| `src/blocklist` | Steam 屏蔽/忽略名单：实时枚举 + `ignored.txt` 兜底 + 2 秒节流 + 本地 SteamID64 缓存 |
| `src/ui_strings` | 读取 `GameUserSettings.ini`，提供 17 种语言的服务器标签、按钮、上局窗口标题/房主/等级/职业文案 |
| `src/players` | 扫描 `PlayerState` → `data/players.txt`，维护玩家名 → SteamID64 反查映射 |
| `src/names` | 三处名字控件的红名 / 恢复原色 → `data/names.txt` |
| `src/server_list` | 服务器列表行房主解析与 `[已屏蔽玩家]` 标签维护 → `data/rows.txt` |
| `src/card_panel` | ESC 玩家列表卡片「主页」按钮（事件驱动 + 200ms 游戏线程落地）；解析 `profile_button.txt` |
| `src/profile_common` | 公共按钮 / URL / UMG 反射 / 切角按钮点击分发工具（原 `profile_legacy`，旧轮询实现早已清理），由 `card_panel` 与 `last_match` 复用 |
| `src/last_match` | 「上局玩家信息」：任务生命周期记录、`last_match_saved.txt` / `last_match_live.txt` 持久化、ESC 顶栏入口按钮、玩家列表弹窗与点击处理 |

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
   [MBPId] constructed v0.2.1 (game-thread updates)
   [MBPId] UI language: [已屏蔽玩家] / 主页
   [MBPId] game-thread hook: EngineTick
   [MBPId] blocklist loaded: 154 ids (source=steam)
   ```

---

## 配置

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

- 调试样式：在 `data\` 下放置空文件 `test_all_names.txt` 会强制把所有找到的名字控件涂红（`names.txt` 状态列为 `TEST_ALL`），删除后下一次扫描恢复原色；仅用于检查红名样式。
- 持久化写入使用临时文件 + `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)` 原子替换；`last_match_live.txt` 只在名单发生变化时写入。

### 可选：`ignored.txt` 回退

MBPId 优先读取 Steam 实时名单；当 Steam API 尚未初始化或不可用、且本次进程从未成功读取过实时名单时，会回退读取旧版导出文件：

```text
...\ue4ss\Mods\MBPMarker\data\ignored.txt
```

格式为每行 `SteamID64<TAB>name<TAB>flags<TAB>exported`，`#` 开头为注释；本 mod 只取第一列的纯数字 SteamID。实时名单一旦成功读取，后续偶发接口失败会保留上一次实时结果，不退回旧文件。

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
| `source=file`         | Steam API 未就绪或 `steam_api64.dll` 未加载；确认 Steam 在线并重启游戏 |
| 没有 `game-thread hook` | 看日志是否回退到 `GameViewportClientTick` / `ProcessEvent`；若都没有，附日志反馈 |
| 队友名字不红                | 看 `players.txt` 是否有该玩家 ID；看 `names.txt` 的控件 PlayerState / 反查 ID 列与状态列 |
| 主页按钮位置不对              | 调 `profile_button.txt` 的 `placement` / `offset_x` / `offset_y`；看 `profile_diag.txt` 的 `config:`、`look:`、`pos:` 行 |
| 「上局玩家信息」按钮位置不对       | 调 `last_match_offset_x` / `last_match_offset_y`（±4096，默认 0）；看 `profile_diag.txt` 的 `config: lastMatchOffset=...` 与 `last_match.txt` 的 `inject: last-match offset=...` |
| 上局玩家窗口 / 名单异常        | 看 `last_match.txt` 的状态与收口记录、`last_match_saved.txt` / `last_match_live.txt`，以及 `UE4SS.log` 中的 `PlayerStates=` 行 |
| 中文界面出现英文文案            | 检查 `GameUserSettings.ini` 的 `Language=` 是否能被识别；看 `UE4SS.log` 的 `[MBPId] UI language:` 行；修改后需重启游戏 |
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
