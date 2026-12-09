# 另一台电脑部署鱼菜共养台架

新电脑上的 AI 可以从零部署本仓库。先检查 Docker 引擎，再配置本机密钥、启动原有容器和验证网页。电脑、ESP32-C6 和用于打开网页的设备须连到能互访的同一局域网。

## 1. 克隆并检查运行环境

```powershell
git clone --branch aquaponics-p4c6 https://github.com/di10555/tomatosmart.git
cd tomatosmart
docker info --format '{{.ServerVersion}}'
docker compose version
```

Windows 首次使用 Docker Desktop 时，启动它并确认 Linux 容器引擎就绪。命令中的 `docker info` 应返回服务端版本。Linux 可使用 Docker Engine 和 Compose 插件。下载依赖和构建原项目镜像需要访问 Docker Hub、Python 和 npm 镜像源。

## 2. 配置网页密码与台架密钥

首次部署执行 `Copy-Item .env.example .env`（Linux 用 `cp .env.example .env`）。如果已有 `.env`，保留原值并补下表。为新部署分别生成随机字符串，在本机编辑器内填写。密码和密钥各用不同的值。部署 AI 可以生成这些值并直接写入本机文件，向操作者交接教师密码时应通过本机安全方式查看。

| 变量 | 本机填写 |
| --- | --- |
| `NEO4J_PASSWORD` | 新部署设至少 16 位随机值。已有数据的部署沿用现有数据库密码 |
| `HYDRO_REAL_ONLY` | `1` |
| `HYDRO_DEMO` | `0`，启用密码登录 |
| `HYDRO_TEACHER_PASSWORD` | 教师网页密码 |
| `HYDRO_ADMIN_PASSWORD` | 如果需要管理员登录，另外设置 |
| `HYDRO_AQUA_DEVICE_KEY` | 24–128 个英文字母或数字，仅供这块主板使用 |

`.env` 和固件的 `local_settings.h` 都已加入 Git 忽略规则。鱼菜台架的控制通道使用 HTTP，请使用可信局域网。另有番茄硬件接入时，再按原 [MQTT 部署说明](../local-emqx.md) 配置 EMQX。识别和知识问答的可选依赖见 [原项目部署说明](../docker-deployment.md)。

番茄识别需要随交付 ZIP 提供的 `tomatosmart/backend/models/tomato-v1.pt`。若在另一台电脑通过 Git 克隆，先将该文件复制到克隆目录下同一路径。原始文件 `best(3).pt` 也可复制后重命名为 `tomato-v1.pt`。用 `Get-FileHash backend/models/tomato-v1.pt -Algorithm SHA256` 核对 [模型清单](../../backend/models/tomato-v1.json)。Compose 已将该目录只读挂载，启动验证 `/api/health` 的 `model.ready` 为 true。

## 3. 启动和验收网页

```powershell
docker compose config --quiet
docker compose up -d --build
docker compose ps
Invoke-RestMethod 'http://127.0.0.1:5176/api/health'
```

Linux 可用 `curl -fsS http://127.0.0.1:5176/api/health`。健康接口应返回 `ok: true`、`demo: false` 和 `real_only: true`。若服务未就绪，执行 `docker compose logs --tail 100 api web neo4j`。首次构建会安装原项目的推理依赖，所需时间和磁盘空间取决于部署电脑。

1. 在部署电脑访问 `http://127.0.0.1:5176/`，选择教师与本机设置的密码。登录后直接进入鱼菜共养工作台的「总览」。
2. 用 `ipconfig` 或 `ip -4 addr` 查部署电脑连接目标 Wi-Fi 的 IPv4。另一台同网段设备改用 `http://电脑的局域网IPv4:5176/#aquaponics` 实测。需要时只为可信局域网放行 TCP 5176。若本机能访问但同网段设备连不上，核对防火墙、访客 Wi-Fi 及 AP 隔离。
3. 首次在网页看到「主板离线」属预期。烧录后，应看到主板在线、读数、操作权限与互锁状态。只在台架空载下验证界面，再按改线文档做实体试验。

## 4. 编译 P4 固件并接入 Wi-Fi

1. 定位 `firmware/AquaRack`。Wi-Fi、电脑地址、端口和设备密钥可全部在台架自带的配网页输入。需要绑定本机探头或启用 TDS 时，将 `local_settings.sample.h` 复制为同目录的 `local_settings.h` 并填写对应硬件选项。已有固件编译用的 Wi-Fi 配置可作为初始值，新网页保存的参数优先生效。
2. 安装 Arduino-ESP32 **3.3.5**，选择 ESP32P4 Dev Module 和早期芯片选项。在工具菜单将 **PSRAM 设为 Enabled**，摄像头的帧缓冲依赖它。摄像头占用 USB OTG 口。若电脑使用 ESP32 的 USB Serial/JTAG 口（Windows 硬件 ID `VID_303A&PID_1001`），将 USB Mode 设为 **Hardware CDC and JTAG**、USB CDC On Boot 设为 **Enabled**，才能在这个口看到程序日志。若接板上 CH343 下载口，则关闭 USB CDC On Boot，让日志走 UART0。
3. 以 USB Serial/JTAG 为例，在默认空载配置下运行 `arduino-cli compile --fqbn esp32:esp32:esp32p4:ChipVariant=prev3,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc --output-dir build/aquarack firmware/AquaRack`。找到实际串口后，使用 Arduino IDE 上传，或执行 `arduino-cli upload -p COM实际号 --fqbn esp32:esp32:esp32p4:ChipVariant=prev3,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc --input-dir build/aquarack firmware/AquaRack`。使用 CH343 时两条命令的 `CDCOnBoot` 改为 `default`。接线见 [改线教程](wiring.md)。
4. 保持三路泵负载断开，按下文完成本地配网。收到样本后，部署电脑的网页显示台架在线。若台架屏幕始终不出现配网信息，可用 CH343 的 115200 串口确认 ESP-Hosted 初始化与热点启动是否成功。C6 引脚方案适用接线文档所列板卡。
5. 在「设备控制」中分别验证双泵、增氧和补光。「近期网页指令」显示服务端排队与主板领取进度。领取后，用主板回报的实际输出与现场动作核对。

### 用手机或电脑给台架配网

1. 首次没有配置时，台架开机后自动开启 `AquaRack-xxxxxx` 配网热点。已有配置时，Wi-Fi 连不上，或台架连续约 30 秒收不到部署电脑的回执，也会开启热点。台架屏幕和 115200 串口会显示热点名、本次开机的随机热点密码与访问地址。
2. 用手机或电脑连上该热点。如果手机提示「无互联网」，选择保持连接。浏览器手动打开 [台架本地配网页](http://192.168.4.1/)；这个地址只用于配网。
3. 填入目标 **2.4 GHz** Wi-Fi 的名称和密码、部署电脑连接同一局域网的 IP 或主机名、端口（默认 `5176`），以及部署电脑 `.env` 里的 `HYDRO_AQUA_DEVICE_KEY`。只改电脑 IP 时，保留 Wi-Fi 名称，密码和设备密钥留空即可沿用。
4. 点击「保存并重启台架」。配置存入主板闪存，重启和断电后继续使用。手机或电脑连回目标网络，再打开原控制网页。台架收到服务端回执后会关闭配网热点。
5. 填错 Wi-Fi 或部署地址时，等约 30 秒，重新看台架屏幕上的热点密码，再进入配网页修正。如果移动到新场地，可以先断开旧 Wi-Fi 或让原服务下线，再用自动开启的热点修改。

### 台架定时循环

当前 `firmware/AquaRack/settings.h` 中的 `TIMED_CIRCULATION` 为 `true`。启动双泵循环后，提升 4 秒、停 1 秒、回流 4 秒、停 1 秒，往复运行。增氧可独立启动，开 4 秒、停 4 秒。上电先关闭三路，按「全部停泵」或主板与服务端失联时停止循环。水位显示由 YW01 原始 AO 换算的估算值。液位和流量不参与定时控制，串口继续输出 YW01 的原始 AO 和 DO。三只泵的额定供电均为 **5 V DC**，接线及启动电压验收见 [供电和改线说明](wiring.md)。进行空载演示时使用支持空转的水泵。

更新网页的电脑在已有克隆目录执行 `git pull --ff-only` 和 `docker compose up -d --build api web`。使用液位闭环控制时，把 `TIMED_CIRCULATION` 设为 `false`，按 [实体联调说明](wiring.md) 验证液位保护和溢流，完成后开启正常负载开关并重新烧录。

## 5. 验收摄像头、识别和 pH

1. USB UVC 摄像头插入 P4 的 USB OTG 口。照片经台架配置的 Wi-Fi 发到部署电脑的 `/api/aquaponics/camera`，地址、端口和设备密钥与遥测共用。主板收到服务端遥测回执后开始抓拍，每约 10 秒取一张新图。取到照片后先停止视频流，再上传 JPEG。串口应看到 `UVC snapshot: ... HTTP 200`。摄像头访问与水泵控制在不同任务运行。
2. 「总览」与「影像识别」自动更新最新抓拍。网页显示后端接收时间及主板的相机诊断。超过 30 秒未收到新照片时，旧图退出实时预览。P4 持续 15 秒未识别到 USB 设备，或整轮 MJPEG 格式均未找到视频流时，会重新探测 OTG 端口。串口若出现 `UVC needs PSRAM`，打开 PSRAM 后重烧。若出现 `UVC stream` 或 `no complete MJPEG frame`，核对 USB OTG 口、摄像头供电和 MJPEG 格式。若已有抓拍字节数但 HTTP 返回 403，核对主板与部署电脑的密钥。HTTP 404 核对现用网页服务是否同时部署了新版后端。
3. 在「影像识别」中点击「识别这张照片」，也可上传本地番茄照片。P4 抓拍和此页上传的照片归属 `AQUA-P4C6`。确认识别结果、原图、标注图均可打开。可按成熟度或最低置信度查看结果。
4. 当前 pH 固定为 6.80，网页标「模拟值」，串口屏标 `SIMULATED`。它只用于展示。赛后先把 `ENABLE_SIMULATED_PH` 设为 false，页面显示缺测；按新传感器的供电、输出和标定要求完成电路，再在 `aqua_ph.h` 的 `readPh()` 返回实测值及 `Measured` 来源。GPIO 与换算由新模块型号确定。

## 交接检查

- 容器使用仓库原有 Compose，网页由原有 Vue 应用提供，FastAPI 处理台架请求；端口 5176 同时服务网页和主板。
- `data/app` 和 `data/neo4j` 保存本次环境的数据。迁移旧档案需另备份，重新克隆只获得源码和配置样例。
- 第 2 版「水路循环」支持触摸调控。用新版 P4 固件配合 `firmware/hmi/AquaRack.tft`，将屏 TX 接 GPIO16（P6-27），见 [屏幕说明](screen.md)。
- [项目与验收范围](project.md) 记录实机待测项。

## 6. 环境趋势与知识问答

「环境监测」显示上下层水温、液位、pH 和 TDS 电压信号。后端每 30 秒从收到的样本中归档一次，保留最近 7 天。页面可切换最近 1 小时、6 小时或 24 小时，并导出该时段的 CSV。趋势 pH 只使用实测读数，定时模式的液位标记为估算。

「知识问答」使用现有 Ollama 配置。关闭 Ollama 时，页面仍可从项目说明中查看常见台架问题。问答请求只携带在线且可信的设备读数，竞赛模拟 pH 只用于界面展示。

已有本机 Ollama 可继续用基础 Compose。若希望模型服务也在 Docker 里运行：

```powershell
docker compose -f docker-compose.yml -f compose.competition.yml up -d --build
docker compose -f docker-compose.yml -f compose.competition.yml exec ollama ollama pull qwen3.5:4b
```

模型会保存在 Compose 命名卷。若修改 `HYDRO_LLM_MODEL`，下载对应名称。下载完成后在「知识问答」点击「检查模型连接」。构建镜像可在 `.env` 设置 `HYDRO_DEBIAN_MIRROR`、`HYDRO_PIP_INDEX`、`HYDRO_VISION_PIP_INDEX` 和 `HYDRO_NPM_REGISTRY` 覆盖镜像源。

另有原 MQTT 番茄架且需要容器 Broker 时，可在上述 Compose 命令的 `up` 前加 `--profile legacy-mqtt`。后台的 MQTT 主机名改为 `mqtt`、端口 `1883`。Broker 默认只向本机发布；确需外部番茄架访问时，将 `HYDRO_MQTT_BIND_IP` 设为可信局域网网卡地址并核对防火墙。P4 鱼菜架继续使用 HTTP 5176。

如需把新项目说明导入 Neo4j，在配置好的宿主 Python 环境运行 `python -m backend.import_project_knowledge`。现有知识条目保留，新增条目附带文档路径和 SHA-256。
