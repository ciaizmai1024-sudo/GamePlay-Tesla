# 实车故障排查与恢复记录：AllPlay 无画面 / 无法触控 & 网易云无声（2026-12-26）

> **说明**：本记录不包含 VIN、序列号、蓝牙 MAC、账号名、令牌或任何个人数据。排查与恢复均在实车安全前提下执行，未修改原厂内核、rootfs、启动链或服务脚本，未重启 `QtCar`。

---

## 一、故障现象

2026-12-26 实车测试收尾后，用户反馈两项异常：
1. **车机网易云音乐无法播放音乐**（无声）。
2. **点击 AllPlay 看不到界面**。
3. **AllPlay 界面恢复后无法触摸点击**（后续补充反馈）。

---

## 二、根因分析

### 1. 网易云无声（直接根因：`wireplumber` 未随 `pipewire` 重启恢复）
此前在排查 `SuperTuxKart` 扬声器噪音（`plughw:0,0` Loopback）时，执行了 `sv restart /service/pipewire`。实车 runit 脚本存在单向依赖：
- `/service/pipewire/finish` 内包含：
  ```bash
  sv d wireplumber
  ```
- `/service/pipewire/run` **不会**重新拉起 `wireplumber`（仅 `/service/wireplumber/run` 内有 `sv up pipewire`）。

因此，自重启 `/service/pipewire` 起，`wireplumber` 持续处于 **`down` 状态约 3.5 小时（`12845s`）**：
- `pw-cli ls Node`（`PIPEWIRE_RUNTIME_DIR=/var/run/pipewire`）仅保留虚拟节点（`mediaserver`、`chromium-app`、`games`、`steam` 等），**缺失全部硬件音频节点**（`TDM-playback`、`ADSP-USB-playback`、`voice-card`、`cobalt`）。
- `audiod` 每 2 秒持续刷屏报错（`/var/log/audiod/current`）：
  ```text
  pwu_link_create:failed to find link info
  do_link_pw:chromium-app:monitor_1 -> TDM-playback:playback_1 link failed (-2)
  do_link_pw:chromium-app:monitor_2 -> TDM-playback:playback_2 link failed (-2)
  do_link_pw:activeSafety:monitor_1 -> ADSP-USB-playback:playback_4 link failed (-2)
  do_link_pw:userFeedback:monitor_1 -> ADSP-USB-playback:playback_3 link failed (-2)
  do_link_pw:turnSignal:monitor_1 -> ADSP-USB-playback:playback_2 link failed (-2)
  do_link_pw:navigation:monitor_1 -> ADSP-USB-playback:playback_1 link failed (-2)
  do_link_pw:ringTone:monitor_1 -> ADSP-USB-playback:playback_6 link failed (-2)
  do_link_pw:emergency:monitor_1 -> ADSP-USB-playback:playback_5 link failed (-2)
  ```
  不仅导致网易云/浏览器（`chromium-app`）无声，还同时影响了导航、转向灯与主动安全提示音链路。

### 2. AllPlay 点开无界面（会话断流 + 音频节点缺失伴随异常）
- `/tmp/allplay-tesla/supervisor.log` 显示 `01:18:19`（车机本地 `UTC-8`）发生过一次 CarPlay/AllPlay 隧道断开：
  ```text
  [iAP2] link=projection tunnel=closed reason=peer_closed rejected=0 frames=11
  ```
  此前正常为 `present_fps=59.9 clock=xpresent`，断开后持续停在：
  ```text
  AllPlay view direct 4.00s frames=0 present_fps=0.0 visible=1 state=video hidden_frames=0 clock=software
  ```
- `xwininfo -id 0x800001` 显示 `AllPlayView`（`1180×1020`, `Map State: IsViewable`, `0 children`）位于 `y = -1020`（未切到前台时 `QtCar` 合成器的正常停放坐标）。
- 在 `wireplumber` 停机期间，AllPlay 的音频输出端也无法建立到硬件节点的链路。

### 3. AllPlay 无法触摸点击（直接根因：`_ALLPLAY_TOUCH_V1` Selection 所有权丢失）
- 此前 `SuperTuxKart` / `Steam` 嵌入测试使用的 `touch_bridge` 执行了：
  ```c
  XSetSelectionOwner(d, _ALLPLAY_TOUCH_V1, owner, CurrentTime);
  ```
  抢走了原厂 `carplay-view`（PID `30608`）对 `_ALLPLAY_TOUCH_V1` 的 X11 Selection 所有权。
- `touch_bridge` 退出后，该 Selection 所有权变为 **`0x0`（空）**，而 `carplay-view` 不会自动重新抢回，导致 `QtCar` 不再向 AllPlay 转发触摸事件（`supervisor.log` 全程 `hid_events=0`）。
- 实车探针验证：
  ```text
  _ALLPLAY_TOUCH_V1: atom=0x1d8 owner=0x0
  ```

---

## 三、修复操作

1. **先确认无遗留测试进程**：核实无 `supertuxkart`、`openclonk`、`steam`、`wine`、`manicminers`、`game_embed`、`touch_bridge` 进程运行（避免恢复音频后再次产生噪音）。
2. **恢复 `wireplumber`**：
   ```bash
   sv up /service/wireplumber
   ```
3. **验证服务与链路**：
   - `sv status /service/pipewire /service/wireplumber /service/audiod /service/qtcar-audiod` 均为 **`run`**。
   - PipeWire 硬件节点（`TDM-playback`、`ADSP-USB-playback`、`voice-card`、`cobalt`）与 **`74` 条 Link** 全部重建。
   - `/var/log/audiod/current` 确认以下关键链路恢复 `linked` 且不再出现 `link failed` 报错：
     - `chromium-app:monitor_1/2 -> TDM-playback:playback_1/2`
     - `mediaserver:monitor_1/2 -> TDM-playback:playback_1/2`
     - `navigation` / `turnSignal` / `userFeedback` / `activeSafety` / `emergency` / `ringTone` -> `ADSP-USB-playback`
     - `voice-card:capture_1` -> `video-chat-voice` / `megaphone-voice` / `speechrec`
   - PipeWire 中出现 `alsa_playback.carplay-allplay`。
   - `/tmp/allplay-tesla/supervisor.log` 显示 AllPlay 恢复出帧（`generation=6`、`present_fps=35.0–35.9`、`clock=xpresent`、`visible=1 state=video`；注：仍伴随偶发 `Audio receive gap 368–415ms` 警告）。
4. **恢复 AllPlay 触摸所有权（车辆停稳后执行）**：
   - 因首次排查时 GPS 日志显示车辆处于行驶状态（`step_m≈14–16 m/s`），未在行车期间重启 `carplay-view`（避免 `allplay.sh` 守护触发 `restart_media.sh`）。
   - 用户确认**安全停稳**后，先审阅 `/tmp/allplay-tesla/restart_media.sh` 确认其**仅重启 AllPlay 自身组件**（不触碰 `QtCar`、`pipewire`、`wireplumber`、`audiod`、内核或 rootfs），再执行：
     ```bash
     sh /tmp/allplay-tesla/restart_media.sh
     ```
   - 复核结果：`restart_media exit=0`，`allplay-rootd`（`4342`）、`carplay-supervisor`（`4415`）、`carplay-allplay`（`4417`）、`carplay-view`（`4418`）重启成功；探针确认 **`_ALLPLAY_TOUCH_V1: atom=0x1d8 owner=0x800001`**（`AllPlayView`）；日志确认 `AllPlay inputs receiver: D-Bus peer verified` 与 `two-way link ready`；`QtCar`（`29982`）与音频四服务保持 `run`。

---

## 四、实车确认结果

用户在车机端实测反馈：
1. **车机网易云音乐**：**正常出声**。
2. **AllPlay 界面**：**已恢复显示**。
3. **AllPlay 触摸点击**：**已恢复正常**。

---

## 五、防复发规范（Runbook）

1. **禁止单独重启 `/service/pipewire`**：如确需重启车机 PipeWire 栈，必须成对操作并复核 `wireplumber` 与 `audiod` 链路：
   ```bash
   sv up /service/wireplumber
   sv status /service/pipewire /service/wireplumber /service/audiod /service/qtcar-audiod
   PIPEWIRE_RUNTIME_DIR=/var/run/pipewire pw-cli ls Node | grep -E "TDM-playback|ADSP-USB-playback"
   tail -n 20 /var/log/audiod/current
   ```
2. **游戏与 Steam 测试静音原则**：优先在用户态配置静音（如 OpenAL `drivers = null`），禁止测试程序直接打开 ALSA `plughw:0,0` Loopback，也不要以重启原厂 `/service/pipewire` 作为常规止噪手段。
3. **测试收尾必查安全底线**：清理游戏/Wine 进程必须按 `/proc/<pid>/exe` 精准匹配（避免遗留 `services.exe` 等子进程，也避免 `pkill -f` 误杀），并在离开前复核 `pipewire` + `wireplumber` 双 `run`、`QtCar` 存活，确保转向灯与主动安全提示音链路正常。
4. **AllPlay 无画面快速排查顺序**：
   - 先查 `sv status /service/pipewire /service/wireplumber` 及 `pw-cli ls Node` 中是否存在 `alsa_playback.carplay-allplay`、`TDM-playback`。
   - 再查 `/tmp/allplay-tesla/supervisor.log` 是否出现 `peer_closed` 或 `frames=0`。
   - 最后查 `DISPLAY=:0.0 xwininfo -id 0x800001 -stats`（未切到前台时 `y=-1020` 属正常）。
5. **禁止抢占 `_ALLPLAY_TOUCH_V1` 后不恢复**：
   - 后续游戏触控桥不得在 AllPlay 共存运行期间永久抢占 `_ALLPLAY_TOUCH_V1` Selection；若实验性测试曾接管 `AllPlayView` 触摸所有权，必须在停车收尾时安全执行 `sh /tmp/allplay-tesla/restart_media.sh`（或走独立视图/专用协议），并复核 `XGetSelectionOwner("_ALLPLAY_TOUCH_V1") == 0x800001`。
   - 车辆行驶状态下严禁重启 `carplay-view`、`allplay` 或任何可能触发媒体/界面重连的守护进程。

---

## 六、2026-12-26 晨间补充故障：喇叭噪音 & 左右转向摄像头全黑

### 1. 喇叭噪音（PipeWire / WirePlumber 异步失步与 AllPlay 音频超时）
- **现象**：无任何 Steam / Wine / 游戏进程存活的情况下，车机喇叭持续出现噪音。
- **根因**：`QtCarAudiod` 在 `06:31:43` 重启后，运行超过 13–16 小时的旧 `pipewire` / `wireplumber` 出现 `TDM-playback` 与 `ADSP-USB-playback` 卡在 `0.0us / ???` 状态；`carplay-allplay` 持续报 `playback write mediaserver failed: Connection timed out` 并反复抢占/释放 `mediaserver cabin`。
- **恢复（确认安全停稳 `step_m=0.00` 后执行）**：
  - 成对执行 `sv restart /service/pipewire` + `sv up /service/wireplumber`（`pipewire` PID `32449`、`wireplumber` PID `32512`）。
  - 随后执行 `sh /tmp/allplay-tesla/restart_media.sh` 恢复 AllPlay 音频与触摸所有权（`NO_AUDIO_ERRORS`）。
- **复核**：`pipewire`、`wireplumber`、`audiod`、`qtcar-audiod` 均为 `run`；`audiod` 无 `link failed` 报错；`card1/pcm1p/sub0`（`TDM-playback`）与 `card2/pcm0p/sub0`（`ADSP-USB-playback`）均为 `RUNNING`，`hw_ptr` 以 `48000 Hz` 稳定推进（实测 `1s` 推进 `48108` 帧）。

### 2. 左右转向中继摄像头全黑（Tailscale 全局 `exit-node` 劫持 `224.0.0.155` 组播入组）
- **现象**：倒车影像正常，左右转向盲区摄像头全黑，`videod-left-repeater-camera`（PID `18564`）与 `videod-right-repeater-camera`（PID `18645`）持续报错：
  ```text
  UDP packets are not being received
  Updating StreamMissing to TRUE
  Blanking videod window
  ```
- **排查证据**：
  - `eth0` 抓包证实 APE（`192.168.90.103`）全速发送全部 4 路 `224.0.0.155` 组播流（5 秒内：`9897` 左中继 `2535` 包、`9896` 右中继 `2513` 包、`9898` 前 `2520` 包、`9900` 后 `2513` 包），**非摄像头硬件或 APE 故障**。
  - `/etc/camera.conf` 中倒车影像使用单播 `192.168.90.100`（不受影响），而左右中继监听组播 `224.0.0.155` 且**未显式指定 `multicast-iface`**。
  - `14:32:09` 车辆唤醒、左右中继从 `NULL` 进入 `PLAYING` 时，此前为 Steam 扫码登录临时启用的 Tailscale 全局 `--exit-node` 尚未关闭（`table 52` 含 `default dev tailscale0`，规则优先级 `5270` 高于 `main` 表），导致内核把 `224.0.0.155`（`9B0000E0`）组播成员关系加到了 **`tailscale0`**（`/proc/net/igmp` 实测 `tailscale0` 持有 `9B0000E0`，`users 2`），收不到 `eth0` 上的流。
- **恢复与安全拦截**：
  - 执行 `/mnt/steam/bin/tailscale set --exit-node= --exit-node-allow-lan-access=false` 清除 `table 52` 默认路由，`ip route get 224.0.0.155` 恢复指向 `dev eth0`。
  - 首次排查时日志显示 `gear:4`、`park_confirmed=0`，**未在非 P 档状态下重启摄像头服务**，仅提示驾驶员依赖实体后视镜并在挂 P 档后恢复。
  - 车辆回到 P 档（`gear:1`、`park_confirmed=1`）并重置套接字后复核（`14:48:07–14:48:09`）：
    - `/proc/net/igmp` 确认 **`tailscale0` 上已无 `9B0000E0`（`224.0.0.155`）**；
    - `videod-left-repeater-camera` 恢复出帧（`TotalFrames=44`, `1.23s`）；
    - `videod-right-repeater-camera` 恢复出帧（`TotalFrames=29`, `0.80s`）；
    - 用户确认转向摄像头与音响均已恢复正常。
- **新增硬性防复发规范**：
  1. **严禁在车机上再次开启全局 Tailscale `--exit-node`**（`table 52` 优先级 `5270` 会劫持 `224.0.0.0/4` 车内组播，影响所有未显式绑定网卡的 `videod` 摄像头流）。后续 Steam 如需代理，仅限进程级代理。
  2. 任何涉及摄像头/媒体/音频服务的重启操作，必须先核验 `park_confirmed=1`（P 档）。

