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

## 3. 启动和验收网页

```powershell
docker compose config --quiet
docker compose up -d --build
docker compose ps
Invoke-RestMethod 'http://127.0.0.1:5176/api/health'
```

Linux 可用 `curl -fsS http://127.0.0.1:5176/api/health`。健康接口应返回 `ok: true`、`demo: false` 和 `real_only: true`。若服务未就绪，执行 `docker compose logs --tail 100 api web neo4j`。首次构建会安装原项目的推理依赖，所需时间和磁盘空间取决于部署电脑。

1. 在部署电脑访问 `http://127.0.0.1:5176/#aquaponics`，选择教师与本机设置的密码。也可从「设备物联」进入「鱼菜共养台架」。
2. 用 `ipconfig` 或 `ip -4 addr` 查部署电脑连接目标 Wi-Fi 的 IPv4。另一台同网段设备改用 `http://电脑的局域网IPv4:5176/#aquaponics` 实测。需要时只为可信局域网放行 TCP 5176。若本机能访问但同网段设备连不上，核对防火墙、访客 Wi-Fi 及 AP 隔离。
3. 首次在网页看到「主板离线」属预期。烧录后，应看到主板在线、读数、操作权限与互锁状态。只在台架空载下验证界面，再按改线文档做实体试验。

## 4. 编译 P4 固件并接入 Wi-Fi

1. 定位 `firmware/AquaRack`，将 `local_settings.sample.h` 复制为同目录的 `local_settings.h`。填目标 **2.4 GHz** Wi-Fi、密码、`DEVICE_KEY`（与 `.env` 相同）和 `DEVICE_URL`。URL 格式为 `http://电脑的局域网IPv4:5176/api/aquaponics/device`。
2. 安装 Arduino-ESP32 **3.3.5**，选择 ESP32P4 Dev Module 和早期芯片选项（命令行 FQBN 为 `esp32:esp32:esp32p4:ChipVariant=prev3`）。按实际板卡和 USB 接口选择端口。先核对板上丝印和 [改线教程](wiring.md)，使用默认空载配置烧录。
3. 若已配置 Arduino CLI，可以运行 `arduino-cli compile --fqbn esp32:esp32:esp32p4:ChipVariant=prev3 firmware/AquaRack`。找到实际串口后运行 `arduino-cli upload -p COM实际号 --fqbn esp32:esp32:esp32p4:ChipVariant=prev3 firmware/AquaRack`，或从 Arduino IDE 上传。
4. 保持三路泵负载断开，打开 115200 串口监视器。烧录后网页应在收到样本时显示在线。若一直离线，依次核对设备 URL、密钥、C6 的 ESP-Hosted 从机固件与 SDIO 配置。C6 引脚方案适用接线文档所列板卡。
5. 完成液位校准、继电器空载试验和独立重力溢流后，再根据 [实体联调说明](wiring.md) 启用负载。网页的「请求已排队」只表明后端收到了点击，实际泵状态以新的主板上报与现场出水为准。

## 交接检查

- 容器使用仓库原有 Compose，网页由原有 Vue 应用提供，FastAPI 处理台架请求；端口 5176 同时服务网页和主板。
- `data/app` 和 `data/neo4j` 保存本次环境的数据。迁移旧档案需另备份，重新克隆只获得源码和配置样例。
- 串口屏底稿和串口绘制程序随仓库提供，见 [屏幕说明](screen.md)。最终绿色界面和烧录文件以选定预览为准。
- [项目与验收范围](project.md) 记录实机待测项。
