# Prototype Instructions

Run the local server yourself and open the preview in the browser available to this environment. Do not give the user server-start instructions when you can run it.

Before making substantial visual changes, use the Product Design plugin's `get-context` skill when the visual source is unclear or no longer matches the current goal. When the user gives durable prototype-specific design feedback, preferences, or decisions, record them in `AGENTS.md`.

When implementing from a selected generated mock, treat that image as the source of truth for layout, component anatomy, density, spacing, color, typography, visible content, and hierarchy.

Build app UI in `src/`. Keep `.openai/hosting.json`, `worker/index.js`, `scripts/prepare-sites-build.mjs`, and `tests/sites-worker.test.mjs` intact so the same local prototype can be handed to Sites. Before a Sites handoff, run `npm run build` and `npm run test:sites`; the build must leave `dist/client/index.html`, `dist/server/index.js`, and `dist/.openai/hosting.json`.

User preference: 物联网页为所有已登录账户提供完整 MQTT 配置，包括服务地址、端口、Client ID、账号、密码、TLS、QoS、Keepalive、自动连接、绑定设备和全部协议主题，并提供保存、测试连接、连接、断开操作。入口固定显示在物联网页标题区；编辑草稿不得被状态轮询覆盖。配置必须写入后端 YAML；密码只允许替换且不得明文回显，连接状态保持只读展示。

User requirement: 知识库与知识图谱必须使用真实 Neo4j 持久化及 Cypher 查询。禁止内存/SQLite 图谱回退；离线明确返回 503，保留源数据真实性标记。

User requirement: MQTT 以 backend/config/mqtt.yaml 为权威配置，遵循用户最新提供的 ESP32-S3 r19 固件与 V1.1 消息格式。固定根主题 tomato_hnsw0001，所有收发使用 QoS 0，遥测每 15 秒，EC μS/cm、水位 cm；CMD 03 为固件雾化泵，不添加独立风扇/水雾命令，不把设备 AI 模式变成平台阈值模式。

User requirement: 页面仅使用真实数据。默认 HYDRO_REAL_ONLY=1，禁止示例初始化、模拟遥测及演示识别；历史演示数据隔离保留，不改标签冒充真实数据。

User decision: 用户确认 best(3).pt 是番茄模型（虽然训练实验名为 strawberry_exp），并授权部署。使用其真实类别 0=Unripe/未成熟、1=Half-ripe/半成熟、2=Ripe/成熟；部署权重位于 backend/models/tomato-v1.pt。实验名不作为作物来源判定，模型识别准确性须用真实番茄照片验证。

User preference: 番茄识别页面提供可调整的最低置信度，默认值为 65%。低于阈值的目标不显示，标注框、结果列表和数量统计保持一致；新推理使用所选阈值，历史原始识别存档保持可追溯。

User requirement: 修复拍照时提示未登录的问题，登录失效时保留已拍照片以便重试。远程热点摄像头按用户提供的 01_WiFi_SCAN.zip 固件接入：ESP32-P4 + UVC，HTTP GET /image，默认 AP IP 192.168.4.1，约每 20 秒发布最新照片。固件实际采集时间未知，不把获取时间冒充采集时间；设备未返回照片时明确报错，不使用替代画面。

User decision: 本机原生 EMQX 适配硬件端，硬件代码和设备配置保持不动。用户确认硬件连接 NANANA，MQTT 服务器为 192.168.31.217:1883。Docker 后端默认通过 host.docker.internal:1883 访问本机 EMQX；网页允许所有已登录账户修改完整 MQTT 配置。密码不得由 API 明文回显；公开 Git 仓库仅保存 YAML 中的环境变量引用，不上传硬件源文件中包含的凭据。

User decision (2026-09-15): 用户授权本次设备网络配置修复作为上述“设备配置保持不动”的例外：将设备保存的 Wi-Fi 从 admin 改为 NANANA，Wi-Fi 密码使用用户已提供的本机值，MQTT 地址从 192.168.124.10 改为 192.168.31.217；允许保存后自动重启。保留固件程序、控制参数及 MQTT 账号密码。现场存在同名 A-tomato 热点，写入前必须核对设备身份与原配置。

User requirement: 系统加入番茄生长周期科普，使用用户提供的发芽期、幼苗期、开花坐果期、结果期四张配图；桌面与手机均提供入口，图片注明用户提供的科普素材，阶段说明不代表当前设备的实测生长状态。

User decision (2026-09-15, 比赛现场): 用户要求简化限制、保持比赛稳定：EMQX 内置授权对 `admin` 与 `tomatosmart-platform` 统一改为白名单 `tomato_hnsw0001/#` 订阅与发布全部允许，其余主题拒绝；修改前快照保存在忽略提交的 `data/emqx-diagnosis/acl-before-competition-whitelist.json`。设备保存的 MQTT 地址更新为 `10.186.117.102`（Wi-Fi 仍为 `NANANA`，账号密码不变，写入前已核对设备页面身份与原配置）；EMQX 节点名保持 `emqx@127.0.0.1`，局域网客户端经 `0.0.0.0:1883` 访问。

User decision (2026-09-15, 比赛现场): 用户要求 MQTT 认证不拦截未填写账号密码的客户端（比赛现场有多台电脑/多设备接入，免去逐个配置账号）。EMQX 内置认证器（`password_based`、`scram`）已禁用，允许匿名连接，账号密码不再校验；授权对全部客户端（含匿名）统一为全局白名单 `tomato_hnsw0001/#` 订阅与发布、其余主题拒绝。修改前的认证与授权快照保存在忽略提交的 `data/emqx-diagnosis/auth-before-anonymous.json`。

User decision (2026-09-15): 成熟度页面“远程摄像头”的默认地址改为 `http://10.186.117.102:500/snapshot`，由后端 `backend/config/camera.yaml` 权威提供（不再硬编码旧固件的 `/image`）。页面修改“摄像头地址”后点击“连接摄像头”立即请求新地址；“保存为默认地址”把当前地址写回后端 YAML，其他账号、刷新页面与后端重启后同样生效。只填 `IP:端口` 时自动补上已配置的路径。地址变更仍需 HTTP/HTTPS IPv4 校验，仅非家长角色可保存；获取时间不得冒充采集时间，摄像头无照片时明确报错。

User clarification (2026-09-15): 摄像头地址以用户当前输入为准。普通连接和刷新仅 GET 该地址，不自动改用其他路径；仅主动“检测连接”可探测其他照片路径。允许连接期间编辑地址，编辑后取消旧请求和旧预览，再点击连接请求新地址。摄像头服务可以位于与网页相同的主机，不仅凭 IP 相同提示地址错误。

Implementation (2026-09-15): 知识问答已接入本机 Ollama `qwen3.5:4b`。知识与关系仍以真实 Neo4j 为唯一来源；模型不可用明确返回 503，无来源不生成诊断。资料修订、收藏和探究记录保留原文、模型回答及当次采样快照。项目文档导入项标记为待核验，不冒充专家农艺知识。

User requirement (2026-09-15): 补齐 ESP32-P4 向电脑 HTTP 推送照片的接收服务，继续使用现有 web/api/neo4j 三个容器。web 额外发布 500 端口，仅代理 /snapshot；后端 POST /snapshot 接收照片、GET /snapshot 提供最新原图。兼容 JPEG/PNG 原始数据及单文件 multipart，最新照片持久化到现有数据卷，不自动写入识别档案；服务接收时间不代表设备采集时间。前端默认 URL 和修改地址的行为保持不变。

User decision (2026-09-15，最新 IP 同步): 用户确认本机局域网地址已改为 `192.168.31.217`，要求同步全部当前连接配置，替代此前比赛现场的 `10.186.117.102`。MQTT 服务地址为 `192.168.31.217:1883`，摄像头默认及照片推送目标为 `http://192.168.31.217:500/snapshot`。EMQX 节点名保持 `emqx@127.0.0.1`，监听保持 `0.0.0.0:1883`；保留匿名连接与 `tomato_hnsw0001/#` 全局白名单。设备端只更新可核实设备的持久化服务器地址，保留固件、账号、密码和控制参数。历史诊断与存档保留原地址以便追溯。

User clarification (2026-09-15，IP 同步范围): 用户随后明确本次只需将配置统一为 `192.168.31.217`，无需继续排查实际网络或切换 Wi-Fi；按指定地址完成软件配置。

User decision (2026-09-16，一键改 IP): 用户要求制作双击运行的改 IP 脚本，并确认范围“和刚才一样”：仅同步电脑端 MQTT 与摄像头配置，自动备份并应用到后端；不切换网络，不修改网卡地址或 ESP32 保存的配置。保留原摄像头端口与路径、MQTT 凭据和主题，以及 EMQX 节点名、匿名连接和授权配置。

User decision (2026-09-30，清理与 IP 统一): 用户要求①删除误入库的孤立文件 `backend/from fastapi import FastAPI.txt`（内容属另一项目，文件名取自代码首行），②统一 IP。IP 统一方向定为 `192.168.31.217`：依据是本机设备端已保存该地址（设备配置保持不动）且 2026-09-15 用户已明确“只需将配置统一为 192.168.31.217”，因此把漏改的 `backend/config/mqtt.yaml` 的 `mqtt.host` 与 `backend/config/camera.yaml` 的 `camera.url` 主机从 `192.168.31.10` 改为 `192.168.31.217`，端口 500、路径 `/snapshot`、QoS、根主题、9 条命令与凭据均保持原样，改动前配置备份在 `data/ip-backups/20260930-174108-45937750/`。docs、README、脚本示例与页面占位原本即为 .217，无需改动。

现场提醒 (2026-09-30): 本机当前实际 WLAN 地址为 `192.168.110.215`（另有 VMware 虚拟网卡 192.168.171.1 / 192.168.229.1），即本机此刻不在 `192.168.31.x` 网段；配置与文档已按要求统一为 `192.168.31.217`，硬件要真正连通仍需本机处于持有该地址的 `NANANA` 网络，换网络后用 `一键修改IP.cmd` 同步即可。

维护提醒 (2026-09-30): `backend/main.py` 曾被提交 `2e117af` 改坏（中文散文入代码导致 `SyntaxError`、多一个右括号、快照函数半成品、约 30 个无关导入），已按原程序最小回退修复；提交或合并该文件前务必先跑 `python -c "import backend.main"` 或 `npm run build` 之类的可运行性检查，避免再次出现“代码看着完整但后端起不来”。


User decision (2026-12-02): 控制网页新增“AI 知识问答”页面（src/Assistant.vue + backend/assistant.py + /api/assistant/status|ask），模型使用本机 Ollama 的 qwen3.5:4b 直接回答通用种植/设备常识；回答明确标注为模型生成、不引用知识库资料，涉及实测数值只引用传入的真实设备上下文（is_stale 标注过期采样）。原有基于真实 Neo4j 的知识库问答与 /api/ask 保持不变。


User preference (2026-12-03): AI 问答页右侧“试试这些问题”的常用问题改为固定回复——点击后直接显示已审核的答案，不调用本地模型（省去 1–3 分钟推理等待）；界面上不得出现“预置答案 / 秒回”等特殊标记，回答气泡样式、免责说明与普通 AI 回答完全一致。其他问题仍由本地 Ollama qwen 推理。


维护提醒 (2026-12-03): 用户误将代码片段粘贴到 `backend/__init__.py`（该文件必须为空）和 `backend/main.py` 的快照接口处，导致后端启动失败、`/api/devices/{id}/snapshot` 路由丢失（页面“保存课堂数据”提示 Not Found）。已恢复两个文件并重建 api。后续改动后端后，先运行 `tomatosmart-deploy\check-backend.ps1`（检查 __init__.py 为空、全部 .py 语法、关键路由存在），通过后再 build；损坏版本备份在 `tomatosmart-deploy\pycharm-backup\`（`__init__.py.broken-20261203.bak`、`main.py.broken-20261203-1909.bak`）。不要把 AI 生成的代码片段直接粘贴进 backend 源码。


User decision (2026-12-03): 总览页原“最新 AI 识别”面板改为“植物生长状态”：标题改为“植物生长状态”，下方用三张大图并排展示最近 3 次 AI 识别的标注图（按时间倒序，带时间与识别目标数说明），保留“进入成熟度管理”按钮；桌面 3 列、平板 2 列、手机 1 列。
