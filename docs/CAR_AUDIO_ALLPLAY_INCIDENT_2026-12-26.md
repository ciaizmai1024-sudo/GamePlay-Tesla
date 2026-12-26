# 实车故障排查与恢复记录：AllPlay 无画面 & 网易云无声（2026-12-26）

> **说明**：本记录不包含 VIN、序列号、蓝牙 MAC、账号名、令牌或任何个人数据。排查与恢复均在实车安全前提下执行，未修改原厂内核、rootfs、启动链或服务脚本，未重启 `QtCar`。

---

## 一、故障现象

2026-12-26 实车测试收尾后，用户反馈两项异常：
1. **车机网易云音乐无法播放音乐**（无声）。
2. **点击 AllPlay 看不到界面**。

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

---

## 四、实车确认结果

用户在车机端实测反馈：
1. **车机网易云音乐**：**正常出声**。
2. **AllPlay 界面**：**已恢复显示**。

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
