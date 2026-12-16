# 开发日志

## 2026-12-16 · 双人 AI 友机与千问 LLM 增强

### 目标

在原有单机弹幕射击玩法上增加第二架 AI 友机，支持三种模式：单人、双人本地AI、双人AI增强。要求本地规则 AI 不联网也能完整运行，LLM 只作为可选的战术与台词增强层，并能在断网、超时或返回异常时自动回退。

### 完成内容

- **规则层**：新增 `GameMode`；`GameEngine` 增加友机状态、独立耐久、受击无敌、退场与复活计时、自动射击和友机子弹归属。玩家生命仍是唯一失败条件，敌方弹幕仍只瞄准玩家，友机受击不清屏。保留单机 `step(Input)` 接口，新增双人 `step(playerInput, allyInput)`。
- **本地 AI**：新增 `LocalRuleAI`，每帧只读引擎状态并输出与玩家相同的按键输入。使用 18 个方向/速度候选的短期弹道与本体风险评分，状态机分为跟随、攻击、避险、护主；友机耐久和退场时间在设置页可配置并持久化。
- **画面与界面**：设置页增加游戏模式、友机耐久（1–9）和友机退场时间（1–10 秒）；战斗中绘制蓝色友机、友机子弹、耐久/模式 HUD，并在事件发生时显示 4 秒 AI 台词；结算页显示收尾台词。
- **LLM 增强**：`LLMAI` 只在开局、Boss 换阶段、残血和结算时调用 OpenAI 兼容的 chat completions 接口。请求异步、单请求在途、4 秒超时；返回 JSON 校验为 `style`、`priority`、`line` 后才生效。无配置、断网、HTTP 错误或解析失败时静默回退本地规则与本地台词池。
- **千问适配**：默认模型 `qwen3.7-plus`；模型名以 `qwen` 开头时请求关闭思考（`enable_thinking=false`）。默认 Endpoint 为 `https://dashscope.aliyuncs.com/compatible-mode/v1/chat/completions`，也支持在设置页替换为控制台提供的业务空间专属地址。
- **配置与测试连接**：Settings → AI接口配置中可填写 Endpoint、模型和 API Key，API Key 使用密码框，只保存在本机 settings.ini；环境变量 `LUNAR_LLM_*` 优先于设置页。新增“测试连接”按钮，使用当前填写内容发送一次最小请求，显示成功/HTTP 状态/超时/网络错误/JSON 解析结果，测试不会自动保存配置。
- **文档与测试**：更新 [QuickStart.txt](QuickStart.txt) 和 [Plan.md](Plan.md)；[EngineTest.cpp](../tests/EngineTest.cpp) 增加友机规则与双人自动通关测试；[UiTest.cpp](../tests/UiTest.cpp) 增加模式和设置页测试；新增 [LLMTest.cpp](../tests/LLMTest.cpp) 覆盖响应解析、无配置回退、请求失败与连接测试失败。

### 验证结果

- 使用 Qt 6.11.2、MinGW 13.1.0、CMake 和 Ninja 成功构建主程序与测试程序。
- CTest 的四组测试全部通过：`EngineTest`、`DataTest`、`LLMTest`、`UiTest`。
- 使用离屏截图检查了设置页、双人战斗 HUD 和开始/残血等事件台词。
- 本会话运行测试时，系统默认临时目录下 `QTemporaryDir` 创建失败，因此将 `TEMP`/`TMP` 指向 `build/tmp` 后执行测试；这是当前测试环境的限制，不是程序逻辑问题。
- 自动化测试没有访问真实模型服务；真实 API 需要在本机填入自己的 Key 后，用“测试连接”按钮或“双人AI增强”模式验证。连接失败测试只访问本机拒绝连接的回环地址。

### 已知限制与后续

- 当前游戏没有道具/掉落系统，因此本地 AI 只实现跟随、攻击、避险、护主四个状态，没有“拾取”状态。
- 战绩数据库没有区分模式，单人和双人成绩仍混在同一张表中。
- AI 台词只是展示内容；LLM 不直接控制飞机，也不能给玩家增加护盾。实际飞行和碰撞仍由本地规则逐帧完成。
- “测试连接”会消耗少量 token。Key 保存在 settings.ini 时为明文，不应提交或分享该文件。
- 部署待办：`tools/deploy.ps1` 目前排除了 TLS 插件；发布打包前需要把 TLS 插件纳入部署，确保打包后的程序能通过 HTTPS 调用 LLM 接口。
