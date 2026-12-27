# 普通电脑双手柄输入验收

仅在独立普通电脑（例如 Ubuntu/Windows/macOS 桌面）运行，不用于车机，不涉及车辆接口、特权、配对、自动重连、输入注入或游戏认证。工具只是通过 Pygame 2 读取当前系统识别的游戏控制器事件。

依赖：Python 3 和 [Pygame 2](https://www.pygame.org/docs/ref/joystick.html)，如尚未安装可在普通 PC 的 Python 虚拟环境使用 `python -m pip install pygame`。

1. 在操作系统的正常设置中连接两只手柄，关闭其他虚拟控制器或游戏。
2. 在普通电脑的项目目录运行 `python benchmarks/desktop/controller_check.py --seconds 60`。
3. 保持测试窗口在前台，两只手柄分别按键并移动摇杆/模拟轴，让标题显示两项输入已收到。两个控制器都要保持连接直到计时结束。
4. 需要人工断开再连接时，改用 `python benchmarks/desktop/controller_check.py --seconds 90 --require-reconnect`。在两个实例已连接时人工断开其中一只，再正常接回并再次测试按键和轴；另一只也要有输入记录。
5. stdout 会输出 JSON，包含临时编号、连接数和输入是否观察到。退出码 0 表示限定的本机 OS 输入检查通过；1 未满足或提前关闭；2 缺依赖或其他错误。可自行保存结果。

测试只确认两个当前 OS 实例的按键事件与相对初始轴值至少 0.5 的变化；设备可能是虚拟实例，不证明是两只实体手柄、同一物理设备重新连接、稳定 P1/P2 映射、游戏内操作、蓝牙稳定性或最终帧率。真实实体手柄、实际游戏、驱动、存储与车辆都未验收。本工具不会采集 MAC 地址、序列号、账号或持久化标识。关闭窗口不会产生成功结果。

CI 使用纯模型与模拟 Pygame 事件，不需要安装 Pygame，不打开真实窗口，不读真实手柄。运行 `python3 tests/test_desktop_controller_check.py`。完整离线 CI 保留原来的测试及安全限制；未修改车辆运行代码。
