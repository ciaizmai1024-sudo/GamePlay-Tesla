# 法律声明、版权与免责声明 / Legal Notice & Disclaimer

> 请在使用、编译、修改或分发本仓库任何内容前仔细阅读本声明。

## 1. 非官方独立项目声明（Non-Affiliation & Trademark Notice）

- **GamePlay-Tesla** 是独立的开源技术研究与本地运行辅助项目，**与 Tesla, Inc.、Valve Corporation、Hazelight Studios、Electronic Arts 或任何上述公司的关联方没有任何隶属、授权、背书、赞助或合作关系**。
- "Tesla"、"Model Y"、"Steam"、"Valve"、"Proton"、"It Takes Two"、"AMD"、"Radeon"、"FSR" 等名称及标识均为其各自权利人的注册商标，本仓库仅在**描述性兼容参考（Nominative Fair Use）**意义下提及，不包含也不再分发任何第三方商标、徽标或受版权保护的美术素材。
- 本项目自绘应用图标 `assets/gameplay.png` 为原创极简几何图案，不含任何第三方品牌标识。

## 2. Root 权限前提与反规避声明（Root Prerequisite & Anti-Circumvention）

- **安装与运行 `GamePlayView` 应用注册组件需要用户对自有设备已具备合法的 `root` 权限**。
- **本仓库不提供、不指导、不包含任何获取 `root` 权限的方法、越狱工具、漏洞利用（exploit）、引导链修改、签名绕过、证书伪造或访问控制绕过代码**。
- 本项目**不包含**以下任何功能：
  - 不屏蔽或干扰车辆 OTA 软件更新；
  - 不解除或修改任何地区地理围栏、服务模式限制或工厂保护；
  - 不修改原厂 Linux 内核、boot 分区、`rootfs`、A/B 分区、车辆控制总线（CAN）或辅助驾驶组件；
  - 不绕过 Steam / 游戏 DRM 或正版授权验证机制。

## 3. 不包含受版权保护资产（No Proprietary Assets Redistributed）

本仓库**严禁且不包含**以下任何文件：
- Tesla 固件、系统二进制、动态库、Qt 头文件、UI 资源或专有 SDK；
- Steam 客户端二进制文件、Windows DLL、商业游戏本体或游戏资源；
- 任何个人账号密码、登录令牌、JWT、Cookie、SteamID、VIN、车辆序列号或个人隐私截图。

构建 `GamePlayView` 所需的 Qt 4.8.7 头文件及互操作配置参数，以及运行期所需的 Steam 客户端和正版游戏本体，均须由用户自行从合法渠道获取并遵循各自许可证与用户协议。

`cmake/gameview/qtcar.{layout,buildids,appbox}` 中仅包含用于**软件互操作与加载前安全校验**的纯数值偏移量及 ELF GNU Build ID，不包含任何受版权保护的程序代码。

## 4. 行车安全与风险自担（Safety & Warranty Disclaimer）

- **严禁在车辆行驶、挂入 D/R/N 档或处于非安全停放状态下使用游戏画面或开启全屏模式**。本项目全屏接口内置驻车门控（`--park-confirmed` / P 档状态校验）。
- 运行第三方程序、加载临时 `tmpfs` 插件或使用 `ptrace` 注册应用图标**可能导致车机界面异常、音频/摄像头中断、电池损耗、数据丢失或影响车辆原厂保修与合规性**。
- 本软件按 **“现状（AS IS）”** 提供，依据 GPL-3.0 许可证第 15、16 条不提供任何明示或默示担保。**所有安装、测试、法律合规与安全风险均由使用者自行承担**；作者及贡献者不对任何直接、间接、附带或后果性损失承担责任。

## 5. 合规建议（Jurisdiction Notice）

使用前请自行核实所在国家/地区关于车辆软件修改、交通安全法规及设备保修的相关法律规定；仅建议在拥有合法所有权且处于封闭安全驻车环境下的设备中进行技术验证。
