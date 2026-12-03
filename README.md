# ModernIME

**官方网站：[了解 ModernIME 与下载安装](https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/)** · [GitHub Releases](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/releases/latest)

ModernIME 是一个面向 Linux 桌面的 Fcitx5 中文输入法，提供全拼/简拼、小鹤与自然码双拼、可配置模糊音、本地用户学习、个人词典与快捷短语、临时英文、候选置顶、拆字查字、离线计算器、符号搜索与收藏、剪贴板历史与收藏，以及独立 GTK3 设置客户端。X11 使用自绘候选栏，Wayland 通过 Fcitx5 连接应用或桌面候选面板。功能和兼容性的实际验证范围见下文及项目验收记录。

## 后端扩展接口（当前源码）

新增学习记录搜索/分页/单项忘记与解除屏蔽、离线词库包管理、中英混合词、用户数据导出/预览/选择恢复、候选笔画/部件筛选及按应用兼容诊断。管理服务通过会话 DBus `org.modernime.Backend1.Execute` 调用；候选筛选在输入拼音后按反引号进入。接口、参数、默认值、数据边界及客户端集成方式见 [后端扩展接口](docs/后端扩展接口.md)。本轮提供后端和现有输入链路入口，没有新增设置页面；领域包是各3词的小型示例，默认关闭，混合示例包默认开启。剪贴板默认不进入备份。

## 官网本地预览

全新官网位于 `website/`，使用原生 HTML、CSS 与 JavaScript，无需安装前端依赖。页面包含实时外观体验、雾紫主题高清客户端截图、功能说明和分平台安装指引。

```bash
python3 -m http.server 4173 --bind 127.0.0.1 --directory website
```

打开 <http://localhost:4173>。设计与维护说明见 [官网开发说明](website/开发说明.md)。官网通过 GitHub Pages 发布，部署保留现有 APT / RPM 软件源；后续软件发行继续使用 main 分支中的当前官网。

## 快速安装与发行包下载

ModernIME 推荐在下列已支持的系统使用 **签名 APT / DNF 软件源**，方便后续升级；也提供 **GitHub Releases 安装包直接下载**与 **源码一键构建安装**。Ubuntu / Debian 与 openEuler 的版本、架构和依赖边界见下表，其他发行版请按源码构建说明准备依赖。

### 方式一：软件源安装与预编译安装包

按下方说明配置对应系统的软件源，或进入 [GitHub Releases 页面](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/releases) 下载适合您系统架构的安装包。已有脚本安装请先[迁移安装渠道](#install-channel-migration)，避免跨渠道覆盖。

#### 平台与资产兼容矩阵

| 资产文件名 / 仓库渠道 | 适配发行版与代号 | 架构 | 最低系统要求与支持边界 |
|---|---|---|---|
| `modernime_0.2.19_{amd64,arm64}_ubuntu24.04.deb` | Ubuntu 24.04 LTS (`noble`) | `amd64`, `arm64` | glibc ≥ 2.39, Fcitx5 ≥ 5.1.7, LibIME ≥ 1.1.5 |
| `modernime_0.2.19_{amd64,arm64}_debian13.deb` | Debian 13 (`trixie`) | `amd64`, `arm64` | glibc ≥ 2.40, Fcitx5 ≥ 5.1.12, LibIME ≥ 1.1.10 |
| `modernime_0.2.19_{amd64,arm64}_debian12.deb` | Debian 12 (`bookworm`) | `amd64`, `arm64` | glibc ≥ 2.36, Fcitx5 ≥ 5.0.21, LibIME ≥ 1.0.16 |
| `modernime-0.2.19-1.fc42.{x86_64,aarch64}.rpm` | Fedora 42 (`fc42`) | `x86_64`, `aarch64` | glibc ≥ 2.41, Fcitx5 ≥ 5.1.12, LibIME ≥ 1.1.10 |
| `modernime-0.2.19-1.fc41.{x86_64,aarch64}.rpm` | Fedora 41 (`fc41`) | `x86_64`, `aarch64` | glibc ≥ 2.40, Fcitx5 ≥ 5.1.x, LibIME ≥ 1.1.x |
| `modernime-0.2.19-1.oe24.{x86_64,aarch64}.rpm` | openEuler 24.09 (`oe2409` 官方验证)<br>openEuler 24.03 SP4（需配置 24.09 EPOL 扩展源） | `x86_64`, `aarch64` | glibc ≥ 2.38, Fcitx5 ≥ 5.0.14 (EPOL), LibIME ≥ 1.0.11 |
| `modernime-0.2.19-1-x86_64.pkg.tar.zst` | Arch Linux / Manjaro / EndeavourOS | `x86_64`（ARM64 附 `PKGBUILD`） | Fcitx5 ≥ 5.0.14, LibIME ≥ 1.0.11, GTK3 ≥ 3.24 |
| `modernime-0.2.19-linux-{x86_64,aarch64}.tar.gz` | Linux 便携免编译包 | `x86_64`, `aarch64` | glibc ≥ 2.34, libstdc++ ≥ 3.4.30, Fcitx5 |
| 源码构建 (`./install.sh`) | 任意 Linux (含 RISC-V 等) | 全架构 | C++20, CMake ≥ 3.24, GCC ≥ 10, Fcitx5-devel |

> 所有 GitHub Releases 二进制资产均附带同名 `.sig` 独立 GPG 签名与 `SHA256SUMS.txt` 校验清单。

#### 1. Ubuntu / Debian 系统（APT 软件源升级与 `.deb` 包）

**方式 A：配置签名 APT 仓库（推荐，支持 `apt upgrade` 持续升级与版本回退）**

ModernIME 采用符合现代 Debian 安全规范的 **Deb822 `.sources` 格式**与独立 `Signed-By` 密钥环（不使用已废弃的 `apt-key` 或全局信任锚），提供 **Ubuntu 24.04 (`noble`)**、**Debian 13 (`trixie`)**、**Debian 12 (`bookworm`)** 的 `amd64` 与 `arm64` 双架构预编译软件源；仓库提供持久化签名密钥指纹核验与双密钥平滑轮换机制（详见 [`packaging/keys/README.md`](packaging/keys/README.md)）：

```bash
# 1. 下载并核验独立 GPG 签名密钥环（二进制 OpenPGP 格式，仅授权给 ModernIME 源）
sudo install -d -m 0755 /usr/share/keyrings
curl -fsSL https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/apt/modernime-archive-keyring.gpg \
    | sudo tee /usr/share/keyrings/modernime-archive-keyring.gpg >/dev/null
sudo chmod 0644 /usr/share/keyrings/modernime-archive-keyring.gpg

# 首次安装建议核对公钥指纹（与仓库及 GitHub Release 中的 KEY-FINGERPRINTS.txt 比对）：
gpg --show-keys --with-fingerprint /usr/share/keyrings/modernime-archive-keyring.gpg
curl -fsSL https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/apt/KEY-FINGERPRINTS.txt

# 2. 写入 Deb822 仓库配置（自动匹配 Ubuntu 24.04 noble / Debian 13 trixie / Debian 12 bookworm）
SUITE="$(. /etc/os-release && echo "${VERSION_CODENAME:-noble}")"
case "${SUITE}" in
  noble|trixie|bookworm) ;;
  *) echo "当前发行版代号 (${SUITE}) 不在预编译 APT 仓库支持范围内，请改用便携包或源码构建 ./install.sh" >&2 ;;
esac
sudo tee /etc/apt/sources.list.d/modernime.sources >/dev/null <<EOF
Types: deb
URIs: https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/apt
Suites: ${SUITE}
Components: main
Architectures: amd64 arm64
Signed-By: /usr/share/keyrings/modernime-archive-keyring.gpg
EOF

# 3. （可选）配置 APT Pinning 优先级
sudo tee /etc/apt/preferences.d/99-modernime.pref >/dev/null <<'EOF'
Package: modernime
Pin: release o=ModernIME,l=ModernIME APT Repository
Pin-Priority: 700
EOF

# 4. 安装与日常升级（升级前自动触发事务级 SQLite WAL 与 LMDB 备份校验）
sudo apt update
sudo apt install -y modernime
# 终端中刷新软件源并仅升级 ModernIME（客户端检查官方版本无需管理员授权）：
sudo apt update && sudo apt install --only-upgrade -y modernime

# 5. 版本回退（在线源保留历史版本，支持指定版本回退）
apt-cache madison modernime
sudo apt install -y --allow-downgrades modernime=0.1.9

# 6. 密钥轮换更新（若项目发布密钥轮换公告，重新拉取合并公钥环即可无缝过渡）
curl -fsSL https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/apt/modernime-archive-keyring.gpg \
    | sudo tee /usr/share/keyrings/modernime-archive-keyring.gpg >/dev/null

# 7. 移除 APT 仓库与签名密钥环
sudo rm -f /etc/apt/sources.list.d/modernime.sources \
           /etc/apt/preferences.d/99-modernime.pref \
           /usr/share/keyrings/modernime-archive-keyring.gpg
sudo apt update
```

**方式 B：离线安装单文件 `.deb` 包**
```bash
# 选择与当前发行版和架构匹配的 .deb 包（如 *_amd64_ubuntu24.04.deb / *_arm64_debian13.deb）：
sudo dpkg -i modernime_*_<arch>_<distro>.deb
# 若系统提示缺失运行库依赖，一键自动修复补全：
sudo apt-get install -f
```

#### 2. Fedora 与 openEuler 系统（DNF/RPM 仓库升级与 `.rpm` 包，支持 `x86_64` 与 `aarch64`）

> [!NOTE]
> **Fedora 与 openEuler 依赖说明**：
> - **Fedora 41 / 42 (`x86_64` / `aarch64`)**：官方仓库原生包含 `fcitx5` 与 `libime`，直接添加仓库配置即可安装。
> - **openEuler 24.09 (`x86_64` / `aarch64`)**：官方验证目标版本。系统自带 EPOL 扩展源原生提供 `fcitx5`（5.1.10+）与 `libime`（1.1.8+），直接启用 EPOL 源即可使用 DNF 仓库在线安装与升级：
>   ```bash
>   sudo dnf config-manager --set-enabled EPOL || true
>   ```
> - **openEuler 24.03 LTS-SP4**：官方默认 OS/EPOL 仓库未内置 `fcitx5` 与 `libime`。若在 24.03 上安装，需额外引入 24.09 EPOL 扩展源并**使用 `includepkgs` 进行精确限定**（仅拉取输入法依赖组件，保留 GPG 校验）：
>   ```bash
>   sudo tee /etc/yum.repos.d/openEuler-24.09-epol.repo << 'EOF'
>   [openEuler-24.09-epol]
>   name=openEuler 24.09 EPOL for Fcitx5
>   baseurl=https://repo.openeuler.org/openEuler-24.09/EPOL/main/$basearch/
>   enabled=1
>   gpgcheck=1
>   gpgkey=https://repo.openeuler.org/openEuler-24.09/OS/$basearch/RPM-GPG-KEY-openEuler
>   priority=99
>   includepkgs=fcitx5*,libime*,xcb-imdkit*
>   EOF
>   sudo dnf makecache --refresh
>   ```
> - 其他 RPM 发行版请使用 `./scripts/package_rpm.sh` 本地构建 RPM 或运行 `./install.sh` 从源码构建。

**方式 A：配置签名 DNF 仓库（推荐，支持 `dnf upgrade` 持续升级）**
```bash
# 1a. Fedora 41 / 42 写入双签名校验 .repo 配置：
FEDORA_VER="$(. /etc/os-release && echo "${VERSION_ID}")"
sudo tee "/etc/yum.repos.d/modernime-fedora-${FEDORA_VER}.repo" >/dev/null <<EOF
[modernime-fedora-${FEDORA_VER}]
name=ModernIME Repository for Fedora ${FEDORA_VER} (\$basearch)
baseurl=https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/rpm/fc${FEDORA_VER}/\$basearch
enabled=1
gpgcheck=1
repo_gpgcheck=1
gpgkey=https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/rpm/RPM-GPG-KEY-modernime
metadata_expire=6h
EOF

# 1b. 或 openEuler 24.09 写入 /etc/yum.repos.d/modernime-openeuler-24.09.repo：
sudo tee /etc/yum.repos.d/modernime-openeuler-24.09.repo >/dev/null <<'EOF'
[modernime-openeuler-24.09]
name=ModernIME Repository for openEuler 24.09 ($basearch)
baseurl=https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/rpm/oe2409/$basearch
enabled=1
gpgcheck=1
repo_gpgcheck=1
gpgkey=https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/rpm/RPM-GPG-KEY-modernime
metadata_expire=6h
EOF

# 2. 刷新元数据缓存并安装 / 升级 ModernIME（首次将提示确认导入 GPG 公钥，指纹可通过 KEY-FINGERPRINTS.txt 核验）
sudo dnf makecache --refresh
sudo dnf install -y modernime
# 后续升级：
sudo dnf upgrade --refresh -y modernime

# 3. 版本回退与移除 DNF 仓库
sudo dnf downgrade -y modernime
sudo rm -f /etc/yum.repos.d/modernime-openeuler-24.09.repo /etc/yum.repos.d/modernime-fedora-*.repo
sudo dnf clean all
```

**方式 B：离线安装本地 `.rpm` 包（已内置 OpenPGP 包签名）**
```bash
# 导入签名公钥后通过 dnf 安装本地已签名 RPM（自动从已配置仓库解析并补齐依赖）：
sudo rpm --import https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/rpm/RPM-GPG-KEY-modernime
sudo dnf install -y ./modernime-*.rpm
```

#### 3. Arch Linux / Manjaro 系统（Pacman 签名仓库与 `PKGBUILD`）

```bash
# 1. 导入并本地信任签名公钥（可在 KEY-FINGERPRINTS.txt 核对指纹）
curl -fsSL https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/arch/modernime-arch-keyring.asc \
  | sudo pacman-key --add -
sudo pacman-key --lsign-key "$(curl -fsSL https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/arch/KEY-FINGERPRINTS.txt | awk '/^Fingerprint:/{print $2; exit}')"

# 2. 在 /etc/pacman.conf 末尾加入签名仓库（当前提供 x86_64 预编译包）
sudo tee -a /etc/pacman.conf >/dev/null <<'EOF'

[modernime]
SigLevel = Required DatabaseRequired
Server = https://sunshine134679.github.io/fcitx5-linux-pinyin-input-method/arch/$arch
EOF

# 3. 同步并安装 / 升级
sudo pacman -Sy modernime
# 或直接安装 GitHub Releases 下载的包：
# sudo pacman -U ./modernime-*-x86_64.pkg.tar.zst

# 4. Arch ARM (aarch64) 或本地打包可使用仓库内 packaging/arch/PKGBUILD：
# ./scripts/package_arch.sh
```

<a id="install-channel-migration"></a>

#### 3.5 安装渠道隔离与可控迁移（`script` ↔ `deb`/`rpm`/`pacman`）

ModernIME 严格区分脚本/源码安装（`channel=script`）与系统发行包安装（`channel=deb` / `channel=rpm` / `channel=pacman`），默认禁止跨渠道直接覆盖，并提供 `modernime-migrate-channel` 与 `modernime-data-guard` 工具完成安全迁移：

```bash
# 1. 检查当前安装来源、manifest、文件归属与版本
modernime-migrate-channel --check

# 2. 从 ~/.local 脚本安装平滑迁移至 Ubuntu/Debian APT 系统包（自动备份并校验；失败时回退程序，保留迁移期间的用户数据）
modernime-migrate-channel --from-prefix "$HOME/.local" --to-channel deb --package-cmd "sudo apt install -y modernime"

# 3. 从脚本安装平滑迁移至 openEuler/Fedora DNF 系统包
modernime-migrate-channel --from-prefix "$HOME/.local" --to-channel rpm --package-cmd "sudo dnf install -y modernime"

# 4. 从脚本安装平滑迁移至 Arch/Manjaro Pacman 系统包
modernime-migrate-channel --from-prefix "$HOME/.local" --to-channel pacman --package-cmd "sudo pacman -S --noconfirm modernime"
```

迁移失败不会自动恢复旧学习、词典或设置。期间新建或修改的外部会话配置也会保留，并在回退日志中提示；备份仍可用于主动恢复。

#### 4. Linux 便携归档（`.tar.gz` 免编译包，`x86_64` 与 `aarch64`，要求 glibc ≥ 2.34）
```bash
# 解压预编译便携包（按需选择 linux-x86_64 或 linux-aarch64）
tar -zxvf modernime-*-linux-*.tar.gz
cd modernime-*-linux-*

# 用户级一键安装至 ~/.local（推荐，无需 root 权限）
./install.sh

# 或系统级安装至 /usr（支持参数传参或环境变量）：
sudo ./install.sh /usr
# 等价于：sudo MODERNIME_PREFIX=/usr ./install.sh
```

归档包含 `install.sh` 和 `uninstall.sh`，与源码安装共享环境集成、安装清单及用户修改保护。安装无需 CMake 或编译器，默认离线；支持 `MODERNIME_PREFIX`、`MODERNIME_CONFIG_HOME`、`MODERNIME_DESKTOP_DIR` 和 `MODERNIME_SKIP_FCITX_RESTART`。卸载时使用安装所选的前缀，例如 `MODERNIME_PREFIX="$HOME/.local/modernime" ./uninstall.sh`。如果从 `/tmp` 或 `/var/tmp` 解压目录运行，必须显式指定 `MODERNIME_PREFIX`。三份内置词典会通过 `XDG_DATA_DIRS` 在安装前缀下定位。

---

### 方式二：从源码一键构建安装

如果您希望从最新源代码自行编译构建，请根据您的发行版准备依赖：

#### Ubuntu / Debian 构建依赖准备
```bash
sudo apt update
sudo apt install \
    build-essential cmake git pkg-config python3 coreutils util-linux ca-certificates libc-bin \
    libsqlite3-dev liblmdb-dev libboost-dev \
    libgtest-dev libbenchmark-dev dbus-daemon \
    libfcitx5core-dev libfcitx5utils-dev fcitx5-modules-dev fcitx5 \
    libimecore-dev libimepinyin-dev libime-bin \
    libgtk-3-dev libpango1.0-dev libayatana-appindicator3-dev
```

设置客户端要求 GTK 3.24 或更新版本。候选字体使用系统原生对话框，默认筛选支持常用中文的字体，可搜索名称或取消筛选查看全部字体。

客户端在现有八个模块中提供学习记录搜索与逐词管理、离线词库包导入/启停、混合词输入键、内置笔画/部件筛选、按应用诊断及本地备份恢复。数据管理通过活动输入法的异步管理接口立即执行；备份默认排除剪贴板，恢复前先比较差异并选择组件，未保存草稿需先处理。词库包保存后由引擎后台加载。

#### openEuler / RHEL / Fedora 构建依赖准备
```bash
# 1. openEuler 用户请确保已启用 EPOL 扩展源（openEuler 24.03 SP4 请先配置上方包含 includepkgs 的 24.09 EPOL 隔离源）：
sudo dnf config-manager --set-enabled EPOL || true

# 2. 安装构建依赖（openEuler 安装 libappindicator-gtk3-devel；Fedora 安装 libayatana-appindicator-gtk3-devel）：
sudo dnf install -y \
    gcc gcc-c++ cmake make git pkgconf-pkg-config python3 coreutils util-linux ca-certificates /usr/bin/ldd \
    sqlite-devel lmdb-devel boost-devel \
    gtest-devel google-benchmark-devel \
    fcitx5-devel libime libime-devel \
    gtk3-devel pango-devel cairo-devel rpm-build \
    libappindicator-gtk3-devel
```

#### Arch Linux / Manjaro 构建依赖准备
```bash
sudo pacman -S --needed \
    base-devel cmake git pkgconf boost python ca-certificates \
    fcitx5 libime gtk3 pango cairo sqlite lmdb libayatana-appindicator
```

#### 执行一键安装

安装与数据备份工具需要 Python 3.10 或更高版本；会话启动使用 `coreutils` 的 `timeout` 限制远程状态查询时间。客户端在线更新使用 Python SSL 与 `ca-certificates` 验证 HTTPS，使用 glibc 的 `ldd` 检查便携包运行库。CMake 会检查这些工具，正常安装仍为离线流程。
```bash
# 克隆仓库 (推荐 HTTPS)
git clone https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method.git
# 或使用 SSH:
# git clone git@github.com:sunshine134679/fcitx5-linux-pinyin-input-method.git
cd fcitx5-linux-pinyin-input-method

# 执行自动安装脚本（默认安装到 ~/.local）
./install.sh

# 系统级安装至 /usr：
# sudo ./install.sh /usr
```

---

### 开发者一键打包工具

项目在 `scripts/` 目录下提供了标准化的本地打包脚本，可在对应系统环境中直接输出规范安装包至 `dist/` 目录：

- **打包 Debian/Ubuntu `.deb`**：运行 `./scripts/package_deb.sh`
- **打包 openEuler/Fedora `.rpm`**：运行 `./scripts/package_rpm.sh`
- **打包 Arch Linux `.pkg.tar.zst`**：运行 `./scripts/package_arch.sh`
- **打包通用便携归档 `.tar.gz`**：运行 `./scripts/package_tarball.sh`

同时项目配置了 GitHub Actions 自动化工作流（`.github/workflows/release.yml`），每次推送版本标签（如 `v0.2.14`）或在 Actions 页面手动触发时，均会在 Ubuntu（`amd64`/`arm64`）、Debian（12/13）、Fedora（41/42）、openEuler（24.09）和 Arch Linux 真实环境中自动完成全平台编译、打包、签名并发布至 GitHub Releases 与 GitHub Pages 软件源。


`install.sh` 会自动完成配置、编译、测试和安装，并且会：

- 安装 Fcitx5 输入法插件和候选栏 UI（自适应 Debian/Ubuntu `lib` 与 openEuler/Fedora `lib64` 路径）；
- 安装离线扩展拼音词典（成语、IT、医学、法律、地名等类别）；
- 安装采用中性浅色设计的 `modernime-settings` 设置客户端；
- 安装桌面菜单入口 `modernime-settings.desktop`；
- 在当前桌面目录生成 `modernime-settings.desktop` 快捷方式；
- 自动写入 `~/.config/environment.d/90-modernime.conf` 与 `~/.xprofile`（兼容 LightDM/UKUI/X11 会话）；
- 在检测到可用的图形和 DBus 会话时尝试重载并激活 ModernIME。

### 常用安装选项与逃生开关

```bash
# 1. 系统级安装至 /usr：
sudo ./install.sh /usr

# 2. 环境受限或跳过测试直接安装（逃生开关）：
MODERNIME_SKIP_TESTS=1 ./install.sh

# 3. 跳过 Fcitx5 自动重启：
MODERNIME_SKIP_FCITX_RESTART=1 ./install.sh

# 4. 源码安装默认启用 Release 优化；需要调试时显式选择：
MODERNIME_BUILD_TYPE=Debug ./install.sh
```

### 桌面会话与环境变量适配（LightDM / UKUI / X11）

`install.sh` 会自动将环境变量写入 `~/.config/environment.d/` 并同步注入 `~/.xprofile`。若您使用的是 LightDM、UKUI、XFCE 或其他非 systemd-user 托管的 X11 会话，请确保以下会话变量生效：

```bash
export GTK_IM_MODULE=fcitx
export QT_IM_MODULE=fcitx
export XMODIFIERS=@im=fcitx
export SDL_IM_MODULE=fcitx
# RPM 64位系统:
export FCITX_ADDON_DIRS="$HOME/.local/lib64/fcitx5:/usr/lib64/fcitx5"
# Debian/Ubuntu 64位系统:
# export FCITX_ADDON_DIRS="$HOME/.local/lib/fcitx5:/usr/lib/x86_64-linux-gnu/fcitx5"
```

## 启动设置客户端

安装后可以从应用菜单或桌面快捷方式启动，也可以直接运行命令行启动：

```bash
~/.local/bin/modernime-settings

# 常用快捷参数（直接打开指定页面）：
~/.local/bin/modernime-settings --overview     # 或 -o
~/.local/bin/modernime-settings --input        # 或 -i
~/.local/bin/modernime-settings --candidates   # 或 -k
~/.local/bin/modernime-settings --dictionary   # 或 -d
~/.local/bin/modernime-settings --clipboard    # 或 -c
~/.local/bin/modernime-settings --learning     # 或 -l
~/.local/bin/modernime-settings --updates      # 或 -u
~/.local/bin/modernime-settings --diagnostics  # 或 --status

# 通用页面参数（支持规范页面名及其中英文别名）：
~/.local/bin/modernime-settings --page candidates
~/.local/bin/modernime-settings --page clip

# 支持子项锚定（如打开个人词典页并聚焦导入功能）：
~/.local/bin/modernime-settings --page dictionary --target dictionary-import

# 单实例与 DBus 通信说明：
# 若已有设置客户端实例在运行，后续命令行调用会通过独立会话 DBus 自动唤起已有窗口并切换到目标页面，不产生多实例弹窗冲突。
# 若传入未知的页面名称，命令行会输出明确诊断并返回非零退出码。
```

设置客户端和输入法插件在同一个仓库中，会随 `./install.sh` 一起构建和安装。若 `~/.local/bin` 不在 `PATH` 中，请使用上面的绝对路径。桌面菜单文件位于：

```text
~/.local/share/applications/modernime-settings.desktop
```

桌面快捷方式会放在系统报告的桌面目录；如果系统没有配置该目录，则使用 `~/Desktop`，中文桌面则兼容 `~/桌面`。

### 设置客户端布局与操作

设置客户端按「工作台」「输入习惯」「候选与外观」「我的词语」「剪贴板」「维护」六个入口组织。候选预览持续可见，可比较已保存效果、切换实际大小；词条列表与详情联动，短语草稿单独保存，学习开关归入输入习惯、学习记录归入我的词语，更新归入维护。保留旧 CLI 页面名和七套主题，统一导航、内容、按钮与浮层；尊重系统禁用动画设置。界面保留标签、值与必要状态，详细帮助按需查看。底部显示待保存设置数量与范围、独立草稿，并提供「放弃修改」和「保存设置」。默认窗口为 980×720，最小为 720×520；较小窗口下内容可滚动，保存按钮始终可见。

标题、设置项与说明文字采用分层字号和字重，导航与底栏保持一致的留白。候选栏使用轻边框、柔和阴影和清晰的选中态，未选中序号弱化显示，便于快速辨认候选正文；外观预览与实际候选栏共用绘制实现。

「界面主题」与「候选栏配色」独立设置。切换界面主题时，新配色从选择器处揭开；放弃修改从底部按钮处恢复，高对比主题进出及系统关闭动画时直接切换。导航选中背景连续移动，搜索定位对目标行作一次短暂提示，保存反馈保留落盘与运行时应用的区别。候选配色、轮廓与间距过渡仅用于设置预览，日常输入候选即时显示。七套界面主题分别协调表面、边框与文字层次，启用类设置统一使用原生开关。

- **工作台**：按当前状态提供检查安装、启动、重新加载或直接启用入口；已加载时直接启用，不重启 Fcitx5。词语、剪贴板与学习记录使用紧凑列表，数量随状态刷新；外观与输入设置直接进入。学习记录页固定搜索与分页，表格内部滚动，选中后显示详情及操作。
- **输入与按键**：配置启用状态、默认输入状态、中英文切换快捷键、以词定字和中文标点；单独的 Shift 与组合键统一在同一个控件中直接按键录制，按 `Esc` 取消。输入方案支持全拼/简拼、小鹤双拼、自然码双拼，共用个人词典和完整拼音学习记录。模糊音支持 `z/zh`、`c/ch`、`s/sh`、`l/n`、`en/eng`、`in/ing` 六组独立开关，默认开启；在拼音方案内展开模糊音即可调整，搜索对应设置会自动展开定位。方案与模糊音保存后自动应用并保留正在输入的按键。输入状态内可开启按应用记忆，并管理应用默认中英规则；规则按 Fcitx 应用标识精确匹配，保存后下次激活应用生效。标点内可调整成对补全、智能半角保护，并在“更多标点设置”选择下划线样式、搜索和编辑逐键固定输出；逐键自定义优先，删除规则恢复原行为。快捷键区可关闭 `Ctrl+Shift+BackSpace` 撤销重选：支持应用内，15 秒内撤回最近一次普通候选提交，新输入、移动光标或切换应用后失效。规则弹窗确认后仍需主窗口“保存设置”，取消或放弃修改不写配置。详见[输入编辑功能接口](docs/输入编辑功能接口.md)。
- **候选与外观**：按可容纳 3–9 个单字候选设置栏宽，词组按实际长度自动分页，翻到已加载末页会按需续取原生候选，已显示项保持原位置；选择已安装字体及 14–28 pt 字号，提供紧凑／标准／宽松间距，以及浅色、深色、经典蓝、青竹绿、暖砂橙、玫瑰粉、雾紫、深海夜、高对比九套配色（默认浅色）；圆润／方正／胶囊轮廓可独立搭配，管理数字选词、英文释义、方向键和候选翻页。顶部预览复用输入法实际的布局与绘制，可切换单字、双字和混合词组示例，在同一栏宽下比较当前页容量。小窗口中显示预览缩放比例，设置字号保持不变；预览不记录学习，也不修改候选排序规则。保存后自绘候选栏和剪贴板菜单热更新外观；GNOME 原生面板通过桌面扩展设置管理；GNOME Wayland 下可从本页直接打开，支持跟随桌面及上述九套配色、三种轮廓和三档间距，修改即时生效。
- **个人词典**：输入词条后从本地离线词库自动建议拼音；已有词优先使用整词读音，新词按汉字组合建议。人名、多音字可直接修改读音或从列表选择；没有可用读音时可手动填写完整拼音。排序加成默认使用 0，收在「高级设置」中，普通添加无需调整。编辑保留已有拼音和排序加成，词条列表以词条和拼音为主；继续支持搜索、删除、导入和导出，导入前可检查冲突与合并结果。保存后运行中的输入法会自动读取词典，通常约 2 秒生效。 同一模块内可切换至「快捷短语」，按缩写或固定文本搜索并新增、编辑、删除；点击「保存短语」（Ctrl+S）单独保存并应用，「放弃短语修改」保留已保存内容。外部修改冲突时可检查并确认合并，应用失败可单独重试。默认按 Super+; 触发快速输入，再输入缩写选词；需要启用 Fcitx5“快速输入 / Quick Phrase”插件，自定义快捷键以用户配置为准。接口与接线说明见 [快捷短语接口](docs/快捷短语接口.md)。
- **剪贴板**：历史内容优先展示，V+2 开关与触发键收在「剪贴板设置」中，搜索定位时自动展开。记录使用类型图标与配色区分文本、链接与代码；默认最多预览两行，超出内容按需展开，全文阅读区可独立滚动并选择文字。复制保留完整内容，删除和清空需要确认。
- **智能学习**：控制候选选择记忆与上下文排序；开启时，获准的当前前文也参与本地语言模型的多字候选与整句解码，无需先反复学习同一句话。关闭上下文或学习、进入敏感输入时停用该语境能力。反复选定的新词还可参与整句解码，与未见过的前后缀组合；关闭学习或进入敏感输入时停用，清空学习后同步移除。页面显示读取进度、记录数量和空库状态；读取失败时显示原因并可重试。清空前自动备份并校验，失败时保留记录；操作结果和备份位置会留在页面上，不被后台统计刷新覆盖。
- **更新与安装**：点击「检查更新」在线查询官方最新正式版本，无需管理员授权；发现新版后主按钮变为「下载更新」，在客户端内下载匹配安装渠道的官方安装包并显示进度；校验完成后点击「重启并更新」，自动安装并重新打开客户端。「重新检查」保留在检查详情中；更新说明、升级引导按需展开。页面自动读取的本地缓存结果明确标注范围；安装渠道未知时不猜测升级命令。搜索详情中的控件时会自动展开对应条目。
- **系统与诊断**：先显示能否正常输入与下一步建议，区分正常运行、等待切换、无输入焦点与不可用；技术检测值收在「运行详情」中，支持手动刷新和重载。

「输入与按键 → 输入辅助」提供临时英文（`Ctrl+Shift+E`）、拆字查字（`u+`）和离线计算器（`v=`）开关。全拼输入 `v` 时，候选菜单也提供「离线计算器 (V=)」，可点选或用 Tab 选中后按空格进入；`v123` 等数字宏保持原用法。拆字和计算器可在原生弹窗中试用，查看部件、结果或简短错误，不必在正文中反复尝试。「候选与外观 → 候选置顶」可按方案和输入搜索、新增、更换或取消规则；新增从实际完整候选中选择，不生成新词，也不恢复被屏蔽的词。规则弹窗取消不改草稿，确认后仍需主窗口保存。详细触发方式、限制与接口见 [输入辅助功能接口](docs/输入辅助功能接口.md)。

「输入与按键 → 简繁输出」读取 Fcitx 的实际状态及自定义快捷键，切换立即生效，独立于主窗口保存与放弃；自绘候选栏和上屏文字同步转换。「输入辅助 → 符号搜索」可按分类、中文、拼音或英文浏览符号、复制及管理收藏，收藏确认后仍需保存设置。「剪贴板」支持后台搜索、仅看收藏、收藏与取消，以及分别清空历史和收藏；这些操作即时保存，清空历史保留收藏。入口、数据边界及 Fcitx 插件要求见 [输入扩展功能接口](docs/输入扩展功能接口.md)。

客户端主题通过 `appearance.client_theme=blue|jade|night|amber|rose|lavender|contrast` 写入原有设置文件，仅影响设置窗口，不改变输入法候选配色或排序。字体选择弹窗同步使用当前主题，统一搜索、字体列表、预览和确认按钮；更新页使用版本叠页图形，诊断页使用输入键盘图形，软件源通过「访问软件源」按钮在浏览器打开，不展示仓库地址。

左侧搜索框按名称与说明查找设置并定位控件，无匹配时提示更换关键词；结果出现后可继续输入，按 `Tab` 或下方向键进入结果，`Esc` 收起结果。`Ctrl+F` 聚焦搜索，`Ctrl+Enter` 保存。修改先保留在草稿中，点击「保存设置」后写入配置；候选外观配置由输入法自动监听应用，无需重启 Fcitx5。

自绘候选栏提供“简约／标准／质感”三档风格：简约采用细腻哑光、轻薄边缘与淡彩选中，标准采用清晰边界、实色选中与柔和阴影，质感采用柔光磨砂、微光内缘与悬浮选中。三档可独立搭配九套配色、三种轮廓及间距；浅色与深色分别调整光照，高对比配色保留实色与清晰边界。风格通过 `candidate.style=minimal|standard|textured` 保存，旧配置默认标准。设计依据与材质边界见 [候选框材质设计](docs/候选框材质设计.md)。

候选配色通过 `candidate.theme=light|dark|classic-blue|jade|amber|rose|lavender|midnight|high-contrast` 保存，轮廓通过 `candidate.shape=rounded|square|capsule` 保存，旧配置默认圆润。风格、配色与轮廓位于实际候选预览下方，选择时立即看到效果，保存后自绘候选栏及剪贴板菜单热更新；放弃修改会恢复已保存外观。GNOME 原生面板的外观继续由“打开 GNOME 面板设置”管理；扩展更新需重新登录桌面加载。

### 在线更新与缓存

进入「更新与安装」页面时只读取本地缓存。点击「检查更新」后，通过 HTTPS 查询 GitHub 官方仓库的最新正式发布，无需刷新系统软件源或输入管理员密码。发现新版后主按钮变为「下载更新」，下载匹配当前安装渠道的官方安装包并核对 SHA256；检查详情中仍可重新查询。下载完成后点击「重启并更新」，客户端沿用原安装前缀和渠道完成安装，随后重启输入法并重新打开设置。存在未保存的设置时，先选择保存、放弃或暂不更新。检查与下载在后台进行，不阻塞界面，也不请求管理员密码。

网络失败或发布信息无效时会显示原因，不把旧缓存当作本次成功检查的结果。安装渠道从正在运行的客户端目录识别，支持用户安装目录与自定义前缀。下载或安装失败时，简短原因直接显示在更新卡片中，完整诊断保留在「检查详情」；底部通知保持单行，5 秒后自动消失。安装失败会保留已下载的安装包，可重试安装。DEB 使用 APT 安装下载的本地包，RPM 使用 DNF 并保留签名校验，脚本安装调用发布包的一键安装程序及原有备份流程，不自动跨渠道覆盖。系统包安装时仍使用系统原有授权机制。当前预编译资产面向 Linux x86_64，DEB 对应 Ubuntu 24.04、RPM 对应 openEuler 24.03/24.09，便携包要求 glibc 2.34 及匹配运行库；没有兼容包时说明原因，不盲目安装。需要在终端升级时可执行：

```bash
# Ubuntu / Debian
sudo apt update
sudo apt install --only-upgrade modernime
# openEuler
sudo dnf makecache --refresh
sudo dnf upgrade modernime
```

「可用版本」保留软件源查询到的版本，即使它低于当前安装版本，也不会用当前版本替换。检查期间暂时禁用重复检查和复制命令；查询失败或输出截断时显示相应原因与重试建议。安装渠道无法识别时明确显示「未识别」。检查结果仅覆盖已配置的软件源，不表示未配置渠道的发行状态，也不证明本地数据健康。实际升级仍由系统包管理器执行。

源码和便携包安装属于 `script` 渠道。源码用户可在仓库执行 `git pull --ff-only && ./install.sh`；便携包用户下载新版后重新运行其安装脚本。若希望持续通过 APT / DNF 升级，先按上文配置签名软件源，再使用 `modernime-migrate-channel` 迁移渠道。升级完成后关闭并重新打开设置客户端以显示新版本；用户词典与学习数据按安装生命周期规则保留。

## 直接使用 CMake

不使用安装脚本时，可以使用已经包含 Fcitx5、LibIME、设置客户端和测试选项的预设：

```bash
cmake --preset fcitx5-debug
cmake --build --preset fcitx5-debug
ctest --preset fcitx5-debug
cmake --install build/fcitx5-debug
```

直接执行 `cmake --install` 只负责安装 CMake 目标，不会代替 `install.sh` 生成当前桌面快捷方式、用户环境文件和自动启动文件。需要完整的一键安装体验时，请使用 `./install.sh`。

扩展词典安装在：

```text
~/.local/share/modernime/pinyin/modernime-knowledge.dict
```

自定义 `MODERNIME_PREFIX` 时会跟随该前缀安装到
`share/modernime/pinyin/modernime-knowledge.dict`。这份词典在本地离线加载，正常构建和运行不需要 Python 或网络；Python 只用于维护者重新生成数据。

## Fcitx5 启动与检查

在正常桌面会话中，安装脚本会尝试自动重载。若输入法没有立即出现，可以在当前用户终端执行：

```bash
modernime-session-init
```

检查当前输入法和 Fcitx5 状态：

```bash
fcitx5-remote -n
fcitx5-remote
```

不要重复启动多个 Fcitx5 实例。如果终端提示已有 Fcitx5 正在运行，应使用 `fcitx5-remote -r` 重载现有实例。

`modernime-session-init` 会检查当前会话：Fcitx5 未运行时通过 `modernime-session-runner` 启动，有进程时重载配置；没有编辑器输入焦点时以输入法注册状态判断就绪。状态查询有超时，避免断连时一直等待。自定义 `MODERNIME_CONFIG_HOME` 同时用于写入配置和启动进程，含空格的前缀也可用于桌面自启。自启与初始化启动的受管进程异常退出（包括强杀）后，按 1、2、4 秒间隔最多重启三次，稳定运行一分钟后重置次数；正常退出、会话总线或原有 Xauthority 消失后停止恢复。不会替换其他入口已经启动的 Fcitx5，也不接管它；此类已有进程需要正常退出后重新运行初始化才能获得恢复能力。此机制不依赖 GNOME 或 systemd 的图形会话目标，适用于 UKUI/X11。

Ubuntu 24.04 和本次实测的 openEuler 24.03 所带 `fcitx5-remote` 支持 `--check`，初始化查询会使用它，避免 D-Bus 抢先启动一个未受监护的进程。更旧版本没有此选项时保留原有激活方式；要获得受管启动，应通过登录自启入口启动。

支持 `--check` 时，监护程序每半秒采样有焦点时的 Fcitx 输入法标识及激活状态，异常重启后恢复最近一次采样；快照仅存于内存，不记录输入文字，也不修改用户设置。崩溃瞬间尚未采样的切换和未上屏内容无法恢复。

GNOME 扩展仅在当前 GNOME 图形与 DBus 会话中自动部署。ModernIME 对自己创建的完整副本记录基线；已有副本、用户修改及旧版无所有权记录的副本均保留，不覆盖、不自动启用。仅在 GNOME Shell 返回的扩展路径与受管目录一致时申请启用，用户后续禁用不会被重复初始化撤销。首次复制后 Shell 可能尚未发现扩展，此时会提示待加载：重新登录后运行 `modernime-session-init`。若已手动确认需要启用，可运行 `gnome-extensions enable modernime-panel@sunshine134679.github.io`。更新扩展文件后也需重新登录才能确认加载新代码。

项目面板使用独立标识 `modernime-panel@sunshine134679.github.io`，避免被 extensions.gnome.org 的上游 Kimpanel 更新替换。升级先发布新版，确认 Shell 已发现后才移除未修改的受管旧副本；尚未发现时保留旧面板，重新登录后再次运行会话初始化。用户禁用偏好、第三方或修改过的旧副本均保留。若旧 Kimpanel 仍启用，初始化会提示先停用它，再启用 ModernIME Input Panel，避免两个面板争用同一协议；扩展中的字体等偏好保持。

文件部署、启用申请与 Shell 当前活动状态分别报告。schema 严格编译或启用失败时，会话初始化返回非零；若安装/渠道迁移的程序事务已经提交，会明确提示“文件已安装/包迁移已完成，初始化未完成”。修复提示中的问题后重跑 `modernime-session-init`，无需重复安装或迁移。自定义 prefix、config-home、data-home 时，重试需沿用对应的 `MODERNIME_PREFIX`、`MODERNIME_CONFIG_HOME`、`MODERNIME_DATA_HOME`。

### 稳定性与长期使用

- 用户词典重载会跳过 LibIME 不接受的拼音条目，避免单个错误词条终止输入进程；歧义拼音拆分按图节点计算，避免穷举大量路径导致卡顿。
- 学习快照按词条分片共享，只更新受影响的分片并预建索引；满容量新增词也只局部淘汰，避免周期性的整库合并卡顿。敏感输入及关闭学习期间不参与共享造词计数，恢复后不会补记。
- 存储启动失败或持续写入失败时，待写学习队列保留最近 100 条事件；后续输入或刷新会触发有界重试，存储恢复后可继续保存。已持久化词库容量仍为 200,000 条，临时故障队列上限不影响历史词库。
- 学习开启时删除候选，系统中文、个人学习和英文补全都遵守同一屏蔽记录，重启后仍有效；明确重新提交该词可恢复学习。关闭学习或处于敏感输入时不执行候选删除，已有屏蔽继续生效。英文补全按完整单词记忆，兼容旧版前缀学习记录。
- 主动筛选后确认的词同样参与学习，反复选择部分词会按实际消费范围提权。输入中清空学习会丢弃旧的造词片段，保留尚未输入完的拼音，新选择可正常重新学习。
- 学习部分词时，加分不再受整句内部拆词方式影响，避免只学习“怎么”却让“怎么会是”错误压过“怎么回事”；重叠的已学词不会重复加分。
- 词典外英文首次输入仅保留学习观察，累计两次后才用于自动补全，旧库的一次误输也遵守此规则；内置英文首次学习保持即时生效。中文模式下，具有词汇证据的元音首字母简拼和混拼保持中文优先，避免生僻英文人名挤占前排。
- 上屏后删字留下单字，会在下一次正常输入前确认并提权；继续删光或仅移动光标不会学习中间残字。有效的空文本会清除旧上下文，密码与敏感场景不会保留待学习内容。
- LMDB 批量学习、上下文裁剪和清空代次使用事务保护：失败整批回滚，重试不重复计数；每词最多八个非空上下文变体，重启后保持一致。
- 设置保存使用后台状态查询，避免远程进程迟缓时阻塞设置窗口；旧重载结果不会覆盖较新的保存状态。
- 词条编辑和删除按打开对话框时的词典版本保存；期间外部修改或刷新会提示冲突，不覆盖其他词条。编辑草稿会保留，原词条已被删除时可点“添加”继续编辑。
- 源码升级只备份将覆盖的安装文件，失败时恢复程序文件并保留升级期间新增的学习和配置。SQLite/LMDB 在线备份校验各自的一致性快照，不会因正常并发输入导致行数误报。
- 数据备份与恢复支持标准 `XDG_DATA_HOME`、`XDG_CONFIG_HOME`，无需额外设置 ModernIME 专用路径。渠道迁移按原所有权记录更新会话启动、环境和桌面入口，保留用户自行修改的文件。
- 便携包安装器内置发行版本，不需要源码或 CMake 缓存；在临时目录运行安装器时，必须明确指定安装前缀，保护检查会在用户数据备份之前执行。`--allow-missing-deps` 等开关不会代替前缀授权。

开发验证运行 `ctest --test-dir build/fcitx5-debug --output-on-failure` 和 `./tests/verify_fresh_clone.sh`。后者在临时 Git 快照中纳入暂存、未暂存和未跟踪改动，再全新克隆、离线安装与卸载；不会修改原工作区的 Git 索引或提交。验证入口隔离 HOME、XDG、ModernIME 数据/配置/构建目录及显示与 D-Bus 会话，取消继承的跳测、GTest 过滤与 Git 路径覆盖，禁止重启日常输入法。CTest 串行执行以保留原生性能门禁，构建并行度仍可通过 `CMAKE_BUILD_PARALLEL_LEVEL` 设置。

若本轮功能回归已完成，仅需验证新克隆的安装交付，可运行 `./tests/verify_fresh_clone.sh --install-only --keep`。该模式仍从干净源码构建并实际安装、检查已安装客户端与插件发现、核对 GNOME 面板标识、执行卸载，但明确跳过通用 CTest/GTest/Benchmark；它不等于完整回归通过，需与本轮已有功能证据配合使用。默认模式的必需测试和报告核验保持不变。

需要保留失败现场或验收证据时运行 `./tests/verify_fresh_clone.sh --keep`，脚本会打印本次目录的绝对路径；默认成功或失败后均清理。保留目录包含源快照 SHA、克隆、构建和安装清单，子测试自行清理的临时对象不保留。源码安装的同一次 CTest 会在构建目录 `Testing/` 中生成 `install-registered.json`、`install-junit.xml` 和 `install-gtest.xml`；fresh-clone 默认模式要求这些原生报告齐全，并按 full/final/headless 核对必需项。安装或测试失败、缺报告、缺必需项、非法跳过或卸载失败均返回非零。无图形环境允许的桌面测试跳过单独记录，不能代替 GNOME/X11、Wayland 或缩放场景的实机验收。

这是环境隔离验证，并非虚拟机或发行版依赖容器：它仍使用本机工具链、系统库及 CMake 实际找到的只读依赖。显式 CMake 依赖搜索路径可以保留，验收时应记录 `CMakeCache.txt` 中的实际来源；命中用户目录中的开发库不能称为干净系统依赖验证。

候选排序采用有界基础先验与常用单字显著度先验，冷启动下常用单字（如“试”、“键”）进入前 5 且核心字稳居第 1；长句输入（如 `nihaoshijie`）中未学习单字前缀（如“你”）直接进入首页候选并支持单字消费。强历史竞争下成熟学习者享受休眠折扣折减，连续选择目标（如 50 次）后彻底扭转偏好，并在进程重开后稳定保持首选。英文前缀补全（如 `compu`）保留最多 3 项合法未屏蔽预测并消费实际输入字节，同时严格保持短拼中文保护与中英双属性仲裁规则。近期明确选择窗口只属于当前会话，失焦/显式重置、敏感或禁学会清理，不作为永久置顶。已有真实学习次数和原时间衰减保留。关闭学习仍遵守已有删除屏蔽，禁学时不会创建新学习数据库。

解码评分按 LibIME 的高分更优语义参与候选排序，纠错与近音补充保留适度扣分；个人词没有原生解码分时，由自身学习和词典证据排序。此次修复保留既有学习、消费范围及权重，固定 78 组输入的首选保持一致；这不代表已经证明整体准确率提升。验证与回退范围见[候选解码评分验收](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/blob/a44f9ac71241130e50c207340fd53133d4372b67/docs/%E5%80%99%E9%80%89%E8%A7%A3%E7%A0%81%E8%AF%84%E5%88%86%E9%AA%8C%E6%94%B6-2026-11-08.md)。

算法维护从[架构与特性契约](docs/ALGORITHM_ARCHITECTURE.md)进入：查模块职责、数据流、参数用途和成熟特性的保护边界；新增、调整或删除特性按[算法变更指南](docs/ALGORITHM_CHANGE_GUIDE.md)记录影响与验证。已实现特性及体验底线继续保存在[算法演化手册](docs/ALGORITHM_EVOLUTION.md)。架构中的迁移阶段和拟建 CI 检查是后续设计，不代表已经完成代码重构。

候选栏的[排序、混排与排版架构](docs/CANDIDATE_PIPELINE_ARCHITECTURE.md)进一步区分评分、整句/前缀组合、宽度分页与选择映射，包含“词频增长但最终位置不变”的隔离回放证据、模块职责及端到端晋升验收目标。核心代码已拆分为召回采集、统一特征、有界先验/排序、会话近期意图、前缀证据和中文席位编排模块；英文/宏统一仲裁、完整追踪与契约 CI 仍按文档渐进迁移。

[个性化与候选栏模拟使用记录](docs/ALGORITHM_USAGE_SIMULATION_2026-10-15.md)记录当前真实引擎逐键回放、连续选词、持久化重载及多尺寸分页选词的结果，并提供可重复运行的人工诊断入口；保留修复前证据，并在第 8 节记录结构优化后的对照结果和测试入口。

## 常用功能与核心特性

- **剪贴板搜索与收藏**：`V+2` 面板按 `Ctrl+F` 搜索，`Ctrl+D` 收藏/取消当前条目；收藏独立保存，清空历史会保留收藏。客户端中文搜索和存储接口见 [输入扩展功能接口](docs/输入扩展功能接口.md)。
- **离线符号搜索**：输入 `v;` 后按中文符号的拼音或英文别名查找，支持标点、数学、单位、箭头、表情及收藏。目录与客户端分类/收藏接口见 [输入扩展功能接口](docs/输入扩展功能接口.md)。
- **简繁切换**：复用 Fcitx `chttrans` 模块的原生动作与快捷键（默认 `Ctrl+Shift+F`），保留现有转换配置；客户端接口见 [输入扩展功能接口](docs/输入扩展功能接口.md)。
- **输入辅助**：支持 `Ctrl+Shift+E` 临时英文、按方案/输入保存的候选置顶、`u+` 后输入部件拼音的离线拆字查字（如 `mumu → 林`），以及 `v=` 离线计算器（如 `v=(2+3)*4 → 20`）。设置及客户端查询接入见 [输入辅助功能接口](docs/输入辅助功能接口.md)。
- **启动预热**：预热 X11 窗口、字体缓存与学习数据，减少首次输入的准备工作；实际响应时间取决于桌面、模型、机器和存储，不能据此视为零延迟。
- **候选缩放适配**：X11 自绘候选栏将光标的物理像素坐标转换为 GTK 逻辑坐标，支持 100%/200% 定位；输入过程中改变 GTK 缩放会重新度量和分页，旧绘制区域不能继续选词。Wayland 继续使用桌面原生面板。
- **托盘与面板快捷入口**：X11 托盘提供中英文切换，以及设置、个人词典、剪贴板历史、系统与诊断入口；GNOME 原生输入法菜单中提供同一组“ModernIME 设置”子菜单。点击直接打开客户端对应页面，已有窗口复用；中英文切换沿用输入法自身的状态动作。自定义前缀安装优先启动插件同目录树中的客户端。
- **正反斜线双键顿号兼容**：全面兼容不同操作系统的打字肌肉记忆，在中文输入状态下按下正斜线 `/` 或反斜线 `\` 均直接上屏中文顿号 `、`；同时在数字（如 `1/2`、`2026/09`）与英文路径中智能维持半角直通；
- **全量中文标点与智能半角直通**：
  - 支持 `（）`、`【】`、`《》`、`“”`、`‘’` 成对补全、光标居中、闭符号跳过和空对删除；需要应用支持周边文本，无选区时生效。
  - 新增连续 ASCII 标识符标点保护、下划线偏好、逐键映射和按应用默认/记忆中英模式。普通候选上屏后可在 15 秒内按 `Ctrl+Shift+BackSpace` 撤销并恢复拼音，支持部分选词。设置界面接入说明、默认值和兼容边界见 [输入编辑功能接口](docs/输入编辑功能接口.md)。
  - 默认智能模式下，尚未选词时按 `_` 保留原始拼写，如 `foo_bar`、`inter_name`；先确认中文候选再按 `_` 或独立输入时仍输出破折号 `——`。
  - 中文状态下支持完整全角标点映射：书名号 `<` -> `《`、`>` -> `》`；方头括号 `[` -> `【`、`]` -> `】`；人民币符号 `$` -> `￥`；省略号 `^` -> `……`；破折号 `_` -> `——`；波浪号 `~` -> `～`；以及常见标点 `.` -> `。`、`,` -> `，`、`?` -> `？`、`!` -> `！`、`:` -> `：`、`;` -> `；`；
  - 智能数字/英文上下文识别：输入 IP 地址、浮点数或英文缩写时（如 `3.14`、`10:30`、`192.168.1.1`），自动保持半角标点直通，绝不破坏代码与网址输入体验；
- **中英文快捷键极速切换与游戏化按键录制**：
  - **单键 Shift 极速切换**：按下并释放单侧 `Shift` 键即可瞬间在中英文模式之间极速切换；带修饰键（如 `Shift + A` 输入大写字母）智能识别不误触；
  - **游戏同款直接按键录制（Key Grabber）**：在设置客户端的「输入与按键」页面中，中英文切换快捷键全面升级为游戏改键交互。可直接点击「Shift」设为单键切换，也可点击当前快捷键按钮后在物理键盘上敲下目标按键或组合键（如 `Control_L+space`、`Control_R+space`、`Alt_L+space`、`Shift_L` 等）即可瞬间捕获并持久化保存；支持按 `Esc` 随时撤销录制或一键「恢复默认」，彻底终结手动输入键名字符串的繁琐易错体验；
- **动态系统日期与时间宏、大写数字与微信同款符号系统**：
  - 输入总开关即时作用于已有输入上下文；关闭后 Shift 与 Toggle 快捷键无法重新启用，重新开启保留此前临时中英模式。
  - 普通拼音组合后输入 `0`（含小键盘）会先提交原始拼音，再将数字交给应用，保持输入顺序。
  - **`v` 模式大写数字与金额换算**：输入 `v` 引导数字（如 `v12345`），首选即出大写金额 `壹万贰仟叁佰肆拾伍元整`，次选标准大写 `一万二千三百四十五`，三选纯数字 `12345`；关闭数字选词后仍可输入数字宏、金额小数和剪贴板触发数字；支持小数（如 `v88.5` -> `捌拾捌元伍角整`），财务会计录入效率翻倍；
  - **动态系统日期时间**：输入 `rq` 提供当前日期（如 `2026年9月23日`、`2026-09-23`），输入 `sj` 提供当前时间（如 `20:30`），输入 `xq` 提供当前星期（如 `星期三`、`周三`）；
  - **标点符号与特殊字符名称次选直出**：输入标点名称（如 `gantanhao` / `gan'tan'hao`），首选为中文词汇 `感叹号`，次选（第 2 候选）即为符号 `！`，三选为半角 `!`；支持 `wenhao` -> `？`、`douhao` -> `，`、`juhao` -> `。`、`dunhao` -> `、`、`fenhao` -> `；`、`maohao` -> `：`、`shuminghao` -> `《》`、`kuohao` -> `（）`、`shenglvehao` -> `……`、`pozhehao` -> `——`、`yinhao` -> `“”`、`bolangxian` -> `～`、`jiahao` -> `+`、`jianhao` -> `-` 等全部标点符号；
  - **希腊字母与学术符号**：拼音输入 `pi` -> `π`、`alpha` -> `α`、`beta` -> `β`、`gamma` -> `γ`、`delta` -> `δ`、`lambda` -> `λ`、`sigma` -> `σ`、`omega` -> `ω`、`phi` -> `φ` 等；
  - **数学公式与度量单位**：输入 `pingfang` -> `²`、`lifang` -> `³`、`sheshidu` -> `℃`、`zhengfu` -> `±`、`wuxian` -> `∞`、`yuedeng` -> `≈`、`budeng` -> `≠`、`suoyi` -> `∴`、`yuanyin` -> `∵`；
  - **货币与统计符号**：输入 `rmb` -> `¥`、`dollar` -> `$`、`ouyuan` -> `€`、`bang` -> `£`、`baifenbi` -> `%`、`qianfenbi` -> `‰`；
  - **图形、箭头与法律序号**：输入 `dui` -> `√`/`✔`、`cuo` -> `×`/`✖`、`jiantou` -> `→`/`←`/`↑`/`↓`、`sanjiao` -> `▲`/`△`、`wujiaoxing` -> `★`/`☆`、`jiefu` -> `§`、`duanluo` -> `¶`、`xuhao` -> `①`~`⑩`；
  - **热门社交 Emoji 表情直出**：输入 `haha` -> `😄`/`😂`、`xixi` -> `😆`、`zan` -> `👍`、`xin` -> `❤️`、`ku` -> `😭`、`ok` -> `👌`、`daniu`/`niubi` -> `🐂`、`doge` -> `🐶` 等；
- **内核稳定性防线（Crash Guard & LibIME 安全保护）**：
  - 自动检测并安全剥离拼音末尾孤立单引号 `'`，彻底消除 LibIME 在分词断句时的 `std::out_of_range` 越界与空音节异常崩溃；
  - 核心按键分发采用全局异常隔离与防御性状态回退，在高吞吐极速连续击键下坚如磐石、零闪退；
- **中文输入与候选交互**：输入拼音后使用数字键选择候选，支持上下方向键（Up/Down）快速翻行，支持 Tab/Shift+Tab 逐项移动高亮，支持鼠标左键选择候选；列表、页面或输入窗口变化时拒绝失效点击，绘制期间已在本地排队的点击不会按新页面解释；
- **候选外观自定义与即时热重载**：候选栏支持按单字候选容量（3~9 个）自定义栏宽与字号（14~28 pt），保持固定宽度并按候选文字长度自适应排版，设置修改后后台文件监听即刻热生效；
- **动态分页**：候选栏按当前候选文字长度与字号动态决定单页显示数量；X11 自绘候选栏还会按光标所在显示器工作区限制宽度，窄屏自动增加分页，光标移动时跟随定位。翻页、方向键和数字键共享连续索引，不会跳过候选；
- **多粒度候选**：输入较长拼音时，首屏会同时提供可信的整句、常用短语和短词候选，减少仅末字不同的整句同音结果占满候选列表；
- **部分选词**：包括模糊音候选在内，选择短语候选时只提交该短语，尚未消耗的原始拼音会继续保留并转换。例如输入 `nihaoalaodi` 后选择“你好啊”，会保留 `laodi` 继续选词；
- **个人词混拼与 AI 术语**：正常分段学会的个人词可通过全拼、纯简拼和逐音节混拼召回，例如 `zi'dai'li`、`zdl`、`zdaili`、`zidli`；显式隔音符也参与音节对齐。离线词典补充“子代理”“主代理”“多智能体”“工具调用”等术语。冷库简拼候选仍受既有排序影响，存在候选不代表所有写法都能首选。
- **口语长句组合**：校准“那你、你继续、说吧”等常用片段，改善“那你继续说吧”等整句拼写；可空格提交整句或逐段选词续打。两项 AI 术语的词典权重经常用简拼对照校准，`zdl` 仍保留“战斗力”首选。
- **智能简拼与高频校准**：全面支持单声母及复合声母（`zh`/`ch`/`sh`）简拼；内置高频简拼校准（如 `bj` 优先“北京”、`dl` 优先“登录”、`sh` 优先“上海”、`wsm` 优先“为什么”、`yqhc` 优先“一气呵成”）；输入复合声母（如 `yqch`）时智能召回拼音候选，防止过早被英文字符抢占，同时保留 `who` 等自然英文词的原生优先上屏；
- **国家通用规范汉字分级防护与怪词/生僻词专项治理**：
  - **《通用规范汉字表》分级防护与 O(1) 罕见字过滤**：内置高频常用汉字与 GB2312 一级常用字（3,755 字）分级防护位图，赋予优先成词权重；针对二级字、生僻冷僻字及康熙部首单字（如 `丨`、`丶`、`艹`、`屮`、`彡` 等）实施大幅降权惩罚（+100.0），彻底根除首屏候选栏被怪词、古汉语冷字或单部首符号挤占篡位的问题；
  - **单音节英文次选消除机制**：彻底消除 137 个单音节拼音（如 `de`、`ge`、`da`、`an`、`ba`、`bi`、`bo`、`ca` 等）第 2 候选常年被无意义生硬英文单词（如 `de`, `ge`, `da`）霸占的问题，单音节输入下原始英文自动沉底至尾部候选，确保前排全部为地道中文（如 `de` -> `的/得/地`、`ge` -> `各/个/歌`、`da` -> `大/打/达`）；同时白名单精准豁免兼具中英双属性的高频英文（如 `can` 保留次选；`like` 为双音节自然呈现）；
  - **单音节严格禁用模糊音插队**：模糊音（平翘舌、前后鼻音）仅在多音节输入或长句纠错中智能激活；在单音节（如 `cang`, `cao`, `cai`）输入时严格锁定精确声韵母，杜绝输入 `cang` 冒出 `常`、输入 `cao` 冒出 `超`、输入 `cai` 冒出 `柴` 的怪异跨拼音插队；
  - **真实词汇成词度（Lexicality）优选与散字组合抑制**：针对系统词典高频成词与扩展词库赋予成词奖励（-3.0），抑制语言模型基于单字暴力笛卡尔积拼凑出的无意义伪词组合；对词频偏低或两字专名（如生僻地名、古籍人名）建立基准抑制，确保“开发”、“怎么”、“当时”等日常生活词汇稳居首选；
  - **高频口语变音与城市/问候简拼直出**：针对高频口语别音误读 `weishime` 自动归一化映射为 `weishenme` 并直出 `为什么`；内置高频问候简拼 `nh` 直出 `你好`、零声母城市简拼 `xa` 智能映射 `xi'an` 直出 `西安`（并智能抑制生僻英文补全 `xanadu`），打字行云流水；
- **极速击键五阶全维度智能拼音容错引擎（Typo Correction）与高频口语长句防劫持**：
  - **双手交替换位与翘舌错位极速纠偏**：极速盲打时右手与左手落键先后的典型错序瞬间复原（如 `snaqian` -> “三千” #1、`sna` -> “三” #1、`cna` -> “残/参” #1、`zna` -> “赞” #1、`zhnag` -> “张” #1、`shnag` -> “商” #1 等）；
  - **介母主元音与鼻韵母反转智能还原**：解决打太快手指交错产生的介音反转（如 `jai` -> “家” #1、`jaiting` -> “家庭” #1、`xai` -> “下” #1、`qai` -> “恰” #1、`jain` -> “见” #1、`tain` -> “天” #1、`gaun` -> “关” #1、`haun` -> “换” #1 等），精准对齐国家通用一级规范常用字；
  - **生僻拼凑词截断根治与日常高频口语长句守护**：全面扩建日常高频口语与打字常见四字长句词库，输入 `dataikuaile` 稳居首选 “打太快了” #1（彻底根除被生硬生僻双字词如 “打胎快乐” 截断截胡的荒谬现象）；同步守护 “开太快了”、“走太快了”、“想太多了”、“吃太饱了”、“来不及了”、“搞不懂了” 等海量常用表达；
  - **未匹配英文字母首位污染清零**：严禁非英文单词的 typo 拼音无脑置顶于第 1 候选（如彻底消灭 `1.snaqian`、`1.jai` 乱码），候选首位永远呈现地道中文候选；
  - **残缺韵尾漏击补全**：自动补偿后鼻音与三元音漏击（如 `zhogguo` -> “中国” #1、`beijig` -> “北京” #1、`xuesheg` -> “学生” #1、`pengyo` -> “朋友” #1）；
  - **重键连击抗抖去重**：自动清洗重复元音击键（如 `zhoongguo` -> “中国” #1、`sheeng` -> “生” #1），同时白名单保护合法双元音英文（如 `good`、`book`、`food`、`need`、`tool`、`keep`、`free` 等）；
  - **QWERTY 物理相邻键误触校正**：基于物理键盘拓扑置换误触（如 `yop` -> “有” #1、`xiab` -> “先” #1、`jintiantianqibucup` -> “今天天气不错” #1）；
  - **英文前缀免疫保护**：严格区分真实长英文前缀与拼音换位，输入 `garag` 优先预测 `garage` #1，确保中英混输零误判；
  - **高频易错音内联读音提示（卡qiǎ住）**：把多音字词记混读音时自动教学——输入 `kazhu`（`卡` 记成 kǎ），首选以「卡qiǎ住」形式在字后内联标注规范读音 qiǎ（《现代汉语词典》第七版），同类覆盖 角色(jué)、睡觉(jiào)、银行(háng)、说服(shuō)、血液(xuè)、粗犷(guǎng) 等 32 个高频词（词表离线随仓库发布并经 Unicode Unihan 逐字校验）；打对读音（`qiazhu`）、简拼（`kzhu`）与错位拼一律不打扰；提示只改展示，不影响候选排序、身份与学习。
- **英文输入、中英双重属性仲裁与智能前缀补全**：内置逾 7.3 万常用离线英文核心词库及 Linux 开发者高频命令（如 `date`, `make`, `sudo`, `diff` 等）：
  - **纯英文单词首位直接上屏**：输入如 `fact`、`good`、`apple`、`test` 等单词时智能置顶为首位候选，按空格一键上屏；
  - **英文单词中文释义内联注释展示（设置页按需开启）**：当英文候选（包括纯英文置顶如 `apple`、前缀补全如 `gara` $\to$ `garage`）展示时，简明中文释义以候选词尾内联注释形式展示（如 `apple [苹果；家伙]`），**不再额外占用独立候选编号**，避免候选序号错位或抢占后续中文候选位；基于 2.56 MB 紧凑二进制词典（ECDICT 离线编译）与 `mmap` 二分查找，纯离线零开销；
  - **中英双重属性成词度仲裁与常用高频词汇防篡位**：当输入的内容既是英文又是合法拼音时（如 `name` -> `na'me`，`like` -> `li'ke`，`date` -> `da'te`），输入法基于词典成词度（Lexicality）进行统一仲裁——若拼音中文为系统词典正规高频成词（如 `name` -> “那么”，`like` -> “立刻”，`women` -> “我们”，`shanghai` -> “上海”），坚守中文词语优先原则，中文稳居首位候选（按空格直接上屏中文），英文词作为次位候选，严禁预测英文或偶发误选篡位挤占高频中文；若拼音中文仅为无词典依据的生僻散字拼凑（如 `date` -> “打特”，`case` -> “擦色”），英文单词默认直接置顶于首位候选，按空格直接上屏命令，且 Preedit 净化为纯净英文；
  - **前缀补全预测与自定义英文术语学习**：输入英文前缀（如 `gara` 自动预测 `garage` 置顶，`appl` 自动预测 `apple`，`syst` 自动预测 `system`，`windo` 自动预测 `window`），并支持自定义专业英文术语学习与前缀召回（如学习 `gnueabihf` 后输入 `gnu`/`gnue` 即可前缀补全）；
- **剪贴板历史与现代化便签卡片流**：
  - **输入时即时召唤**：在中文输入状态输入触发字母（默认 `v`）后紧跟触发数字（默认 `2`）即可打开剪贴板垂直列表；键盘上下方向键可在列表间逐项移动游标，普通横向候选栏支持按上下方向键整页快速翻页；全面支持鼠标左键无死区几何命中并直接单击选词上屏；
  - 外部删除或清空后，未变化的系统剪贴板不会重新收录；实际复制内容发生变化后才再次记录。没有待保存内容时不回写旧历史；保存失败的重试会在最新磁盘历史上合并新复制条目，保留外部删除结果。
  - 无读取权限或临时读取失败时保留历史文件，权限恢复后重读；只有确认结构损坏才在写入锁内重新核实并备份隔离，避免误处理外部编辑器已修复的历史。
  - 历史加载、重载与保存由后台线程处理。首次加载时 V+2 显示“正在读取剪贴板”，读取失败显示“剪贴板暂不可用”；提示不能上屏，加载完成后可直接选择，Esc 取消后不会自动重开。已打开的正常列表保持顺序，重新打开时使用最新历史。最多保留 30 条，每条不超过 1MiB；满容量长文本菜单仍有可感知的打开开销，实测范围见[异步持久化验收](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/blob/a44f9ac71241130e50c207340fd53133d4372b67/docs/%E5%89%AA%E8%B4%B4%E6%9D%BF%E5%BC%82%E6%AD%A5%E6%8C%81%E4%B9%85%E5%8C%96%E9%AA%8C%E6%94%B6-2026-11-08.md)。
  - 仅在功能和输入总开关开启、ModernIME 为当前输入法、输入框有焦点且未标为 Password/Sensitive 时采集。启动或恢复采集后的首次读取仅建立基线，避免补记暂停期间的内容；首次轮询前的新复制也可能被跳过，之后内容发生变化才记录。此保护依赖应用正确报告敏感状态，不能识别所有复制来源；原有 Shift 中英切换不暂停采集。
  - **设置端历史管理**：设置客户端剪贴板页面采用紧凑记录卡片，以文字标签区分代码、网址、多行与纯文本，并显示行数；超过 2 行或 120 字符的长条目自动折叠精简预览，配备专属「展开 / 收起」按键实现无缝代码等宽展开；提供单项即时复制/删除与全量清空二次确认；删除按界面所选文本定位，即使外部插入或重排历史也不会删错条目；支持 `modernime-settings -c` 命令行直达；
- **智能个性化学习引擎（PersonalEngine）与 LMDB 高性能持久化**：
  - **科学调频与指数半衰期衰减**：融合对数词频平滑 $\alpha \ln(\text{count}+1)$、严格半衰期指数衰减 $\tau = T_{1/2}/\ln 2$ 与 Surrounding Text 上下文亲和加权；支持分段造词（如连续输入 `王→绍→龙` 自动聚合学习人名 `王绍龙`、`候选→栏` 聚合为 `候选栏`）、以词定字（`[` 提取首字、`]` 提取末字并按对应音节对齐学习）以及上屏后删字修正检测；
  - **单字与高频词基准保护防篡位机制**：针对单字、短拼（如 `de` $\to$ `的`）和系统核心高频词汇（如“那么”、“我们”、“上海”）建立基准保护防线，杜绝偶发性单次误选或长英文词将固有高频首选项篡位挤占的问题；
  - **Surrounding Text 上下文感知与隐私防线**：安全提取光标前 UTF-8 边界对齐上下文用于重排加权；在焦点切换、光标移动或重置时自动失效回退；在 `Password` 与 `Sensitive` 敏感输入场景下严格阻断上下文读取与学习落盘；
  - **LMDB 持久化与 SQLite 自动无损迁移**：支持基于 `MDB_DUPSORT` 精确游标与 `MDB_SET_RANGE` 范围游标的 LMDB 存储引擎（50,000 词条热路径 P99 仅 `20~39 us`），支持进程内同路径共享句柄、`MDB_MAP_FULL` 动态扩容、损坏备份自愈，以及从旧版 `learning.sqlite3` 到 LMDB 的自动无损迁移（保留原 SQLite 文件不删除）；
- **多行业专业深度词库与网络流行语全覆盖**：
  - **人名、日常高频表达与专业术语扩充**：内置多音字校验管线，覆盖常见人名、日常口语短语及六大行业术语，严格校验拼音与词频，杜绝新增词条抢占常用词；
  - **IT 与研发领域**：覆盖微服务、异步调用、中间件、负载均衡、依赖注入、容器化、持续集成、单点登录、灰度发布、单元测试等核心高频研发词汇；
  - **财务与会计领域**：覆盖应收账款、增值税专用发票、累计折旧、资产负债表、现金流量表、损益表、财务报表、结转成本、贷记卡、汇算清缴等；
  - **临床与医疗领域**：覆盖血常规、计算机断层扫描、磁共振成像、心电图、冠状动脉、扁桃体炎、动脉粥样硬化、支气管哮喘、葡萄糖注射液等；
  - **法律与法务领域**：覆盖民法典、知识产权、仲裁协议、连带保证、不动产权属、诉讼时效、侵权责任、违约责任、补充协议、不可抗力等；
  - **学术与科研领域**：覆盖交叉验证、置信区间、假设检验、梯度下降、神经网络、强化学习、随机变量、特征值、回归分析、协方差等；
  - **社交与网络流行**：覆盖吃瓜、躺平、绝绝子、破防、芭比Q、种草、拔草、摸鱼、凡尔赛、打工人等高频网民用语；
  - 专业词条权重与多音节词汇优化，确保行业专业术语优先级高于零碎拼凑单字；
- **用户词典与学习记录热重载**：设置客户端可管理本地词条和专业词汇，底层词典与学习缓存支持后台热重载；
- **学习数据清空**：设置端清空会自动刷新活动学习缓存，支持 SQLite WAL 与 LMDB；清空前尚未落盘的旧队列不会恢复已删记录，清空后的首次新选择可正常保存。轮询使用不等待写锁的只读连接，避免存储故障阻塞输入。
- **简拼学习排序**：高频简拼使用统一排序优先级，常用词保留默认保护；充分学习且评分优于可信常用词的候选可晋升首选，排序不依赖候选初始顺序。
- **默认离线安全**：候选转换、动态分页、模糊音与拼写恢复、简拼匹配、用户学习和扩展知识库均在本地运行，默认不发起任何网络请求。

## 快捷输入指南

以下列出金额、日期、符号和日常拼音的使用示例。实际候选会随模型、配置、上下文和个人学习变化。

### 1. `v` 模式大写金额与数字换算速查

针对财务会计、商务合同场景，全面支持 `v` 引导的大写金额与大写数字直出，无需切换外部转换工具：

| 键盘输入 | 首选（按空格直接上屏） | 次选 | 三选 | 典型应用场景 |
| :--- | :--- | :--- | :--- | :--- |
| `v12345` | `壹万贰仟叁佰肆拾伍元整` | `一万二千三百四十五` | `12345` | 银行转账、商务合同、报销发票 |
| `v88.5` | `捌拾捌元伍角整` | `八十八点五` | `88.5` | 零售收据、日常记账、餐费核算 |
| `v1000000000000` | `壹兆元整` | `一兆` | `1000000000000` | 兆级整数，零分组不追加单位 |
| `v1000000` | `壹佰万元整` | `一百万` | `1000000` | 大额资产结算、财务审计 |
| `v2026` | `贰仟零贰拾陆元整` | `二千零二十六` | `2026` | 年份大写、公文编号 |

整数转换支持去除前导零后最多16位（0–9999999999999999）；金额大写最多两位小数，不自动舍入。小数超过两位时仅提供保留全部小数位的中文数字及数字原文；整数超范围时保留数字原文。例如 `v1.001` 首选“一点零零一”，`v10000000000000000` 首选原数字。`v` 模式的数字键继续录入数字，使用空格或方向键选择后空格提交；回车提交含 `v` 的原始预编辑文本。

金额、数字、日期、时间及符号快捷转换正常上屏，但不计入个人词频或自动造词；删后反馈、删除候选与留字也不会将这些生成内容写入学习库。

### 2. 四阶智能拼音容错与击键抗抖速查

日常极速打字容易发生漏击、误碰邻键或按键颠倒，ModernIME 四阶智能纠错引擎可自动识别并在候选第一位精准纠正：

| 错误类别 | 错误输入用例 | 纠错后首选 #1 | 纠错机制与说明 |
| :--- | :--- | :--- | :--- |
| **残缺韵尾漏击** | `zhogguo` | **中国** | 自动补偿后鼻音缺失（`*og` -> `ong`） |
| **残缺韵尾漏击** | `beijig` | **北京** | 自动补偿后鼻音缺失（`*ig` -> `ing`） |
| **残缺韵尾漏击** | `xuesheg` | **学生** | 自动补偿后鼻音缺失（`*eg` -> `eng`） |
| **残缺韵尾漏击** | `pengyo` | **朋友** | 自动补偿三元音缺失（`*yo` -> `you`） |
| **重键连击抗抖** | `zhoongguo` | **中国** | 自动过滤意外连击元音，保护 `good`/`book` 等合法英文 |
| **物理邻键误触** | `yop` | **有** | 基于 QWERTY 键盘物理拓扑计算最近邻置换（`p` -> `u`） |
| **物理邻键误触** | `xiab` | **先** | 邻键校正（`b` -> `n`），优先成词 |
| **物理邻键误触** | `jintiantianqibucup` | **今天天气不错** | 长句复合容错（末尾 `p` 自动校正为 `o`） |
| **字母倒序颠倒** | `yuedign` | **约定** | 击键时序反转校正（`gn` -> `ng`） |
| **字母倒序颠倒** | `tina` | **天** | 经典错位还原（`ina` -> `ian`） |
| **字母倒序颠倒** | `chifna` | **吃饭** | 经典错位还原（`fna` -> `fan`） |

### 3. 希腊字母、数学度量、符号与 Emoji 表情速查

| 类别 | 拼音代码 | 候选输出 | 典型用途 |
| :--- | :--- | :--- | :--- |
| **标点符号** | `gantanhao`, `wenhao`, `douhao`, `juhao`, `dunhao`, `shuminghao`, `kuohao` | ！, ？, ，, 。, 、, 《》, （） | 输入标点名称次选直出对应标点符号 |
| **希腊字母** | `pi`, `alpha`, `beta`, `delta`, `lambda`, `sigma`, `omega` | π, α, β, δ, λ, σ, ω | 数理推导、算法分析、学术论文 |
| **数学公式** | `pingfang`, `lifang`, `wuxian`, `yuedeng`, `budeng`, `zhengfu` | ², ³, ∞, ≈, ≠, ± | 上标幂次、极限推导、误差区间 |
| **推导符号** | `suoyi`, `yuanyin` | ∴, ∵ | 逻辑推导、几何与代数证明 |
| **温度与单位** | `sheshidu` | ℃ | 临床病历、温度与气象记录 |
| **货币符号** | `rmb`, `dollar`, `ouyuan`, `bang` | ¥, $, €, £ | 财务报表、跨境电商、汇率记录 |
| **统计符号** | `baifenbi`, `qianfenbi` | %, ‰ | 数据分析、年化利率、千分比统计 |
| **常用图形** | `dui`, `cuo`, `sanjiao`, `wujiaoxing`, `lingxing` | √/✔, ×/✖, ▲/△, ★/☆, ◆/◇ | 审核确认、待办清单、等级评定 |
| **方向箭头** | `jiantou`, `xiangyou`, `xiangzuo`, `xiangshang`, `xiangxia` | →, ←, ↑, ↓ | 流程指引、状态流转、导航指示 |
| **法律序号** | `jiefu`, `duanluo`, `xuhao`, `yuanquan` | §, ¶, ①~⑩, ①~⑤ | 法律条款、条文结构、要点编排 |
| **社交表情** | `haha`, `xixi`, `zan`, `xin`, `ku`, `ok`, `daniu`, `doge` | 😄/😂, 😆, 👍, ❤️, 😭, 👌, 🐂, 🐶 | 微信日常聊天、社群互动、点赞 |
| **动态日期** | `rq`, `sj`, `xq` | 2026年9月23日, 20:30, 星期三 | 自动获取系统当前日期、时间与星期 |

### 4. 常用高频词保障与怪词/生僻词治理速查

| 拼音输入 | 优化后首选与前列候选 | 优化前常见痛点与怪词现象 | 治理机制与保障策略 |
| :--- | :--- | :--- | :--- |
| `de` | **1. 的  2. 得  3. 地  4. 德  5. 登** | 次选（第 2 候选）常年被生硬英文 `de` 霸占 | 单音节英文次选消除，原始英文沉底 |
| `ge` | **1. 个  2. 各  3. 歌  4. 割  5. 格** | 次选被生硬英文 `ge` 霸占，打字极易误选 | 单音节英文次选消除，高频汉字占满首屏 |
| `da` | **1. 大  2. 打  3. 达  4. 答  5. 搭** | 次选被生硬英文 `da` 抢占 | 单音节英文次选消除，纯正地道中文直出 |
| `dian` | **1. 点  2. 电  3. 店  4. 典  5. 垫** | 康熙部首冷字 `丶` 抢占首选或高位 | GB2312 一级字保障，部首生僻字符重度降权 |
| `cang` | **1. 藏  2. 仓  3. 苍  4. 舱  5. 沧** | 模糊音插队将翘舌音 `常`（chang）挤入高位 | 单音节严格禁用模糊音插队，精准锁定声韵母 |
| `cao` | **1. 草  2. 操  3. 曹  4. 槽  5. 糙** | 模糊音插队将翘舌音 `超`（chao）挤入高位 | 单音节严格禁用模糊音插队，精准锁定声韵母 |
| `zenmeyang` | **1. 怎么样  2. 怎样  3. 怎么** | 候选列表末尾冒出生僻怪字 `谮` | 同音候选过滤生僻字，强制限定 GB2312 一级字 |
| `kaifa` | **1. 开发  2. 开发者  3. 开放** | 词典生僻两字专名抢占首选 | 降低生僻专名词典加成，生活高频词稳居首位 |
| `weishime` | **1. 为什么** | 提示无此拼音或拼凑生僻散字 | 口语变音别读（`shime` -> `shenme`）智能归一化 |
| `nh` | **1. 你好** | 仅显示散字或偏僻词 | 问候高频简拼直出保护 |
| `xa` | **1. 西安** | 英文前缀联想 `xanadu` 或散字切分 | 零声母城市简拼直出，抑制低频长英文干扰 |

### 5. 质量与性能说明

此前的商业输入法评分表缺少可复核的同条件测量，已撤下；目前不宣称固定的对标达成率、超越商业输入法或零延迟。已实施能力、直接测量条件和剩余边界见[升级路线图](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/blob/535fbb3df9f78de553584e6d00d2bdc29ba7dacc/docs/%E5%85%A8%E9%9D%A2%E5%8D%87%E7%BA%A7%E5%AE%A1%E8%AE%A1%E4%B8%8E%E8%B7%AF%E7%BA%BF%E5%9B%BE-2026-11-08.md)。版本化质量语料及跨应用桌面综合验收仍在推进，局部构建和检查通过不代表整体产品验收完成。

### 拼音内部音节歧义

全拼保留 `xian / xi'an`、`jie / ji'e` 等合理内部拆音，不必先手动输入隔音符才能召回多音节词。对于相同完整击键，已收录词与单字按可比较的位置先验竞争，继续保留常用原生首字保护和个人学习。当前模型下 `xian` 默认“先”首选、“西安”第2，重复选择后可学为首选；`xianren` 可输入“西安人”，选取前缀“西安”仍保留 `ren`。需要明确拆音时仍可使用隔音符。

v0.2.1 输入改进：离线独立语境模型只调整当前前文与候选首词的衔接，保留系统主模型的简拼、句内解码及个人学习。前文最多32字符、每位置保留4种分词；“气球”后`chongqi`与“他的”后`shenqing`在空学习库分别首选“充气”“神情”。模型缺失时回退原系统模型，关闭上下文或学习时停用语境评分。附加模型约39MiB，当前诊断进程峰值内存约增加36MiB；不代表所有语境均能正确判断。

单字也可利用明确语境，例如“我们去公”后输入`yuan`首选“园”。退格留字学习结算后继续保留当前有效前文，Qt6/X11中删去“公园”的“园”再输入可正确补回；无上下文时保留原单字排序。

### 候选质量诊断与回放

开发构建可开启 `MODERNIME_BUILD_TOOLS=ON`，增量编译 `modernime_pinyin_diagnose`。例如（将构建路径换成自己的目录）：

```bash
cmake -S . -B build/dev -DMODERNIME_BUILD_LIBIME_PINYIN=ON -DMODERNIME_BUILD_TOOLS=ON
cmake --build build/dev --target modernime_pinyin_diagnose -j4
build/dev/tools/modernime_pinyin_diagnose --input chongqi --expected 充气 --pinyin "chong'qi" --before 气球
python3 tools/replay_pinyin_quality.py --binary build/dev/tools/modernime_pinyin_diagnose --output build/质量回放
```

单例输出JSON，包含实际切分、词典完整词条查找、混排前评分、最终名次/来源/消费范围、上下文开关对照；`--scheme xiaohe|ziranma`使用双拼，`--learn 5`通过实际选择重复学习，再用新会话观察最终排序。工具使用临时个人词典与学习库，不修改日常数据。默认词典/模型来自系统，扩展与热词明确使用本次构建产物，可用`--dictionary/--model/--context-model/--extension/--hotwords`指定；独立语境模型默认使用本次构建产物，其实际加载路径与摘要也写入回放记录。

回放使用版本化的`data/pinyin/候选质量-v1.tsv`，输出`环境.json`、`汇总.json`和`候选诊断.jsonl`，记录二进制、词典、模型及LibIME运行库的SHA-256，并分别呈现解析、词典、分词、语言模型、上下文和用户词频证据。命令退出0仅表示测量完成，未达标目标始终保留在汇总中；这些定向样本不代表总体准确率。未进入首批不等于词库不存在，整句不在词典中也不等于缺词；单次耗时包含诊断采集，不是桌面按键到像素延迟。目前记录实际时钟，尚未提供固定时钟重放。

## Wayland 与会话说明

X11 会话使用 ModernIME 自绘候选栏，锚定到光标下方，靠近屏幕底部时翻到上方。Wayland 会话使用应用提供的候选面板或由 Fcitx5 选择可用的桌面面板；GNOME Shell 面板需启用随项目提供的输入法面板扩展（Kimpanel）。安装、自启与设置中的重启均保留自动 UI 选择。请勿在 Wayland 下强制 `-u modernime-ui`：GTK 自绘弹窗无法跨应用定位。“系统与诊断”会区分GNOME面板未安装、等待重新登录、未启用、运行中和旧面板运行中；已发现但未启用的项目面板可直接启用，无需重启Fcitx5。概览会提示面板未就绪，并提供诊断入口。GNOME 面板的字体、配色、轮廓和间距通过“候选与外观 → 打开 GNOME 面板设置”调整，默认跟随桌面；设置客户端的自绘预览不代表该面板；扩展不可用时请在“系统与诊断”检查会话与扩展状态。

Ubuntu 24.04 / GNOME 46 的隔离桌面已验证原生 GTK、Qt 5.15 Wayland、Chrome 157 原生 Wayland 和系统概览搜索通过实际按键上屏中文；概览搜索支持在表情后插入中文而不破坏已有字符。Chrome 使用 `--ozone-platform=wayland --enable-wayland-ime --wayland-text-input-version=3`，Fcitx 的 IBus 前端需启用。随项目提供的扩展现会在 GNOME 46 新输入连接建立后恢复已有输入焦点及输入框类型；已验证先打开浏览器、再启动输入法时无需重新聚焦即可输入中文，密码框仍保持原始输入。该恢复适配仅针对 GNOME 46；扩展更新仍需重新登录加载。跨应用验证与限制记录在[升级路线图](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/blob/535fbb3df9f78de553584e6d00d2bdc29ba7dacc/docs/%E5%85%A8%E9%9D%A2%E5%8D%87%E7%BA%A7%E5%AE%A1%E8%AE%A1%E4%B8%8E%E8%B7%AF%E7%BA%BF%E5%9B%BE-2026-11-08.md)，不代表所有应用版本和显示配置均已验证。

概览搜索现在共用 GNOME 原生异步输入链路，扩展只负责候选面板和菜单，不再同步拦截搜索框按键或自行插入提交文本。概览搜索与上述 Wayland 浏览器均需要 Fcitx 的 IBus 前端；若曾手动禁用，请在 Fcitx 附加组件中重新启用。GNOME 46 已验证空格及实际鼠标选词、表情后的中文插入和退出概览后的面板隐藏。

GNOME 原生 Chrome 已验证在组合输入期间从100%屏幕移至150%屏幕：候选面板跟随合成器提供的光标位置，完整留在目标屏内，移动后可继续提交。Qt 5 在本次环境使用应用自身的候选窗口，也完成了跨屏后的输入；其外观不等同于 GNOME 面板或 X11 自绘候选栏。

所有 ModernIME 自己的配置和数据都保存在当前用户目录下，不修改系统其他输入法：

```text
${XDG_CONFIG_HOME:-$HOME/.config}/modernime/
${XDG_DATA_HOME:-$HOME/.local/share}/modernime/
```

`libime-bin` 提供构建内置离线拼音词典和语境模型所需的 `libime_pinyindict`、`libime_slm_build_binary`，全新 Debian/Ubuntu 环境需与开发库一起安装。语境模型源数据随仓库提供，构建不额外联网下载。

## 自定义安装位置

可以通过环境变量指定用户前缀和构建目录：

```bash
MODERNIME_PREFIX="$HOME/.local/modernime" \
MODERNIME_BUILD_DIR="$HOME/.cache/modernime-build" \
./install.sh
```

自定义安装后，设置客户端路径、桌面入口和卸载清单都会使用该前缀。安装器在启动环境、会话环境文件和自启入口中配置 `FCITX_ADDON_DIRS` 与 `XDG_DATA_DIRS`，让 Fcitx 同时发现插件和输入法元数据；设置客户端重载也会根据实际可执行文件位置补齐这些路径。`MODERNIME_CONFIG_HOME` 和 `MODERNIME_DESKTOP_DIR` 可分别隔离会话配置与桌面目录，`MODERNIME_SKIP_FCITX_RESTART=1` 可禁止重启当前输入法。

配置目录不同于 `$HOME/.config` 时，默认不修改 `$HOME/.xprofile`。需要同步指定的会话文件时可设置 `MODERNIME_XPROFILE_FILE=/path/to/profile`；`MODERNIME_SKIP_XPROFILE=1` 可完全跳过。安装清单记录实际路径与生成块，重装和卸载保留被修改的块及文件中的其它用户内容。卸载会使用记录的路径，无需再次设置会话文件参数。

## 版本升级与版本回退指南

### 1. Ubuntu / Debian (DEB 原生包)

- **升级**：下载与当前操作系统版本及架构严格匹配的 DEB 包（`ubuntu24.04` / `debian13` / `debian12`），使用 APT 执行事务升级以自动校验并补齐可能的新依赖：
  ```bash
  sudo apt-get install --reinstall ./modernime_<new_version>_<arch>_<distro>.deb
  ```
  升级完成后，在当前用户桌面会话中执行 `modernime-session-init` 或重载输入法：
  ```bash
  fcitx5-remote -r
  ```
- **回退**：下载历史版本的 DEB 包，通过 `--allow-downgrades` 参数安全回退：
  ```bash
  sudo apt-get install --allow-downgrades ./modernime_<old_version>_<arch>_<distro>.deb
  ```

### 2. Fedora / openEuler (RPM 原生包)

- **升级**：使用 DNF 或 `rpm -Uvh` 执行同名包原子升级（**切勿使用 `rpm -ivh`**，避免同名多版本冲突）：
  ```bash
  sudo dnf upgrade ./modernime-<new_version>-1.<distro>.<arch>.rpm
  # 或使用 rpm:
  # sudo rpm -Uvh ./modernime-<new_version>-1.<distro>.<arch>.rpm
  ```
  安装后以普通桌面用户身份运行 `modernime-session-init` 刷新环境与会话。
- **回退**：使用 DNF 或 `rpm --oldpackage` 回退到指定旧版本：
  ```bash
  sudo dnf downgrade ./modernime-<old_version>-1.<distro>.<arch>.rpm
  # 或使用 rpm:
  # sudo rpm -Uvh --oldpackage ./modernime-<old_version>-1.<distro>.<arch>.rpm
  ```

### 3. Arch Linux / Manjaro (Pacman 原生包)

- **升级**：通过 `sudo pacman -Syu modernime` 或本地签名包升级：
  ```bash
  sudo pacman -U ./modernime-<new_version>-1-x86_64.pkg.tar.zst
  ```

### 3. 便携绿色包 (Portable Tarball) 与源码安装

- **升级**：解压新版本压缩包后直接运行 `./install.sh`。安装器具备暂存完整性校验、旧版 v0.1.6 扁平插件目录自动迁移，并在每次升级前使用在线 SQLite WAL Checkpoint + Backup API（含 `PRAGMA integrity_check` 校验）及 LMDB 备份机制，自动将用户自适应学习数据库完整备份至 `~/.local/share/modernime/learning.sqlite3.backup-<timestamp>` 与 `learning.lmdb.backup-<timestamp>`。用户自定义词典（`user-dictionary.txt`）和个性化配置会被严格保护，哈希保持不变。
- **回退**：解压旧版本便携包或切换到旧版本源码标签，运行 `./install.sh` 重新部署程序，保留当前学习、词典与配置。如需主动恢复自动备份，先退出 Fcitx5 和设置客户端，再运行 `modernime-data-guard --restore --backup-dir '完整备份目录'`；例如选用 `~/.local/share/modernime/backups/<timestamp>`，自定义数据路径时沿用原来的环境变量。此操作会恢复该备份包含的数据与设置；工具会先校验备份中的数据库、词典及配置，发现损坏即拒绝写入。
- **安装渠道切换注意**：系统已通过 DEB 或 RPM 原生包安装时，请勿使用 `sudo ./install.sh /usr` 强制覆盖系统前缀；如需切换至便携包或源码构建版，请先通过系统包管理器（`apt remove` / `dnf remove`）卸载原生包，或使用非 root 默认用户前缀（`~/.local`）部署。

## 卸载

在仓库目录执行：

```bash
./uninstall.sh
```

卸载脚本根据安装清单移除 ModernIME 自己安装的文件，并保留桌面目录中的其他文件。环境文件、自启入口和桌面快捷方式会保留安装时的内容快照；如果文件被用户修改过，重装和卸载会保留它并提示手动处理。卸载会继续清理其它未修改的产物，并保留清单供处理后再次运行。没有所有权快照的旧安装文件会按未托管文件保护。

源码和便携卸载还会先清理当前用户未修改的受管 GNOME 扩展，并仅撤销 ModernIME 曾申请、且用户未改变的启用状态。设置恢复失败会停止卸载，保留程序和记录供正确用户会话中重试；被用户修改的扩展及其记录会保留。启用状态查询需要匹配的 GNOME 会话，离线卸载不能假报已恢复。新面板所有权记录位于配置目录 `modernime/session-managed-files/modernime-panel.json`；旧版 `gnome-extension.json` 继续用于旧副本的迁移、卸载和渠道转移。

如果用户已手动删除副本，清理命令会释放旧记录，并明确保留无法确认归属的 GNOME 启用设置。渠道迁移在目标包验证成功后交接受管副本的所有权，不在包事务中先删除扩展；包安装失败保留原副本与启用状态。交接失败会保留恢复助手并给出命令，应先完成交接再初始化目标会话。

DEB/RPM 包管理器不遍历用户主目录。若需要同时移除此用户的受管扩展，请在卸载系统包**之前**以普通桌面用户运行：

```bash
modernime-session-init --remove-gnome-extension
```

此命令只处理扩展，不重启 Fcitx5、不改其他会话配置。包已移除时可从源码运行 `MODERNIME_PREFIX=/usr ./scripts/modernime-session-init --remove-gnome-extension`，并沿用安装时的配置/数据路径。旧版遗留的无记录副本仍由用户自行备份或移除；回退到尚无此保护的旧版时，须先备份扩展并避免运行旧版初始化脚本，旧程序不会遵守新记录。

已完成任务的过程报告与旧计划通过[历史资料索引](docs/历史资料索引.md)追溯；现行规范、接口和版本说明继续保留在 `docs/`。

## 版本更新记录

### v0.2.19（2026-12-03）

- 设置界面全面焕新：调整选项后自动生效无需手动保存，新增「跟随系统」深浅色主题、候选栏配色色卡网格与工作台「随手试打」体验区，并精简维护页移除用不到的「应用诊断」。
- 桌面托盘菜单支持一键「切换中英文」「切换中文标点」「切换简繁体」及直达常用设置页面，同时修复切换分页残留焦点框等细节问题。
- 详见 [v0.2.19 发布说明](docs/releases/v0.2.19-发布说明.md)。

### v0.2.18（2026-11-27）

- 完成全链路深度修复：精准保护 `daan`/`hunan`/`jinan` 等合法拼音切分、修正中英混输后标点与 `Ctrl+[`/`Ctrl+]` 不漏发、完善双拼边界及 Shift 短按与连发防误触。
- 新增候选栏滚轮翻页与选中胶囊边缘命中、修复零宽/零高光标跟随并扩展 Kimpanel 至 GNOME 45–49；强化密码管理器剪贴板避让、WAL/LMDB/备份稳健性及设置客户端异步生命周期。
- 详见 [v0.2.18 发布说明](docs/releases/v0.2.18-发布说明.md)。

### v0.2.17（2026-11-21）

- 补充合法音节介韵母漏键与「漏键+前后鼻音模糊音」复合纠错支持，同时以合法音节守门保护正常正音词首选与常规零额外开销。
- 详见 [v0.2.17 发布说明](docs/releases/v0.2.17-发布说明.md)。

### v0.2.16（2026-11-20）

- 新增拼音智能纠错（全拼漏键、音节内换位及邻键误触容错）与预编辑分隔符 `'` 动态重排，始终保留原始输入字母与手动 `'`。
- 设置客户端「输入习惯 → 拼音与状态」新增“拼音智能纠错”与“预编辑自动分词”开关，支持搜索直达与配置热生效。
- 详见 [v0.2.16 发布说明](docs/releases/v0.2.16-发布说明.md)。

### v0.2.15（2026-11-18）

- 修复含大写字母输入时的候选混入问题，优先保留纯英文候选与真正的中英混排词汇。
- 修复大写入串、单字优先级恢复、长句与常见搭配排序、左右方向键选词及无上下文配对标点输入。
- 详见 [v0.2.15 发布说明](docs/releases/v0.2.15-发布说明.md)。

### v0.2.14（2026-11-14）

- 修复部分候选和筛选选词的学习提权、清空后的旧片段误学，以及整句分词差异造成的排序偏移。
- 扩展误选干扰、习惯反转、双后端重开和候选分页回放，保持学习阈值、遗忘规则和词库容量。
- 调整原生设置客户端与学习记录面板，完善词典异步操作和数据保护；更新官网功能展示与连续操作演示。
- 详见 [v0.2.14 发布说明](docs/releases/v0.2.14-发布说明.md)。

### v0.2.13（2026-11-14）

- 改善中英文候选排序与智能学习，减少误输入英文长期占位和生僻英文抢占中文简拼的问题。
- 增加学习记录管理、离线词库包、备份恢复与诊断入口，完善词条草稿和用户数据保护。
- 优化长剪贴板预览、词典筛选及查字操作，修复 GNOME 面板与安装卸载问题。
- 修复旧版 Fcitx5、GLib 的构建兼容性。详见 [v0.2.13 发布说明](docs/releases/v0.2.13-发布说明.md)。

### v0.2.12（未发布）

- 构建兼容修复通过，RPM 门禁发现新增词库与笔画数据尚未计入固定文件边界；保留原标签，修正精确清单后改发 v0.2.13。

### v0.2.11（未发布）

- 修复 Fcitx5 兼容问题后，便携包构建发现旧版 GLib 常量缺失；保留原标签，修复后改发 v0.2.12。

### v0.2.10（未发布）

- 发行构建被旧版 Fcitx5 的接口兼容问题阻断，保留原标签，修复后改发 v0.2.11。

### v0.2.9（2026-11-12）

- 精修七套客户端主题的明暗层次、文字对齐、焦点与弹窗外观，统一页面切换、菜单展开和操作反馈。
- 修复鼠标操作后焦点框残留、弹窗标题栏下方缝隙，以及外观菜单展开不流畅的问题；保留键盘焦点和系统禁用动画偏好。
- 自绘候选栏新增简约、标准、质感三档风格，独立搭配九套配色与三种轮廓；简约使用细腻哑光与淡彩选中，质感使用柔光磨砂与悬浮层次。
- 隐藏运行详情中重复的正常状态提示。入口、材质边界与升级方式见 [v0.2.9 发布说明](docs/releases/v0.2.9-发布说明.md)。

### v0.2.8（2026-11-12）

- 为会话自启和初始化启动增加异常退出后的有限重启，修复 openEuler 初始化查询经 D-Bus 抢先启动非受管进程的问题。
- 恢复最近采样的 Fcitx 输入法及激活状态，避免进程恢复后仍只能直接输入英文；正常退出不自动重启。
- 已在 openEuler 24.03 LTS-SP4、UKUI/X11 的真实 GTK3 输入框验证中文输入、强杀后继续输入、英文模式保留及正常退出；这不等同于其他应用和桌面环境的完整验收。升级后的启用步骤与边界见 [v0.2.8 发布说明](docs/releases/v0.2.8-发布说明.md)。

### v0.2.7（2026-11-12）

- 正式分发本轮更新说明阅读修复与概览交互改进；详细内容见 [v0.2.7 发布说明](docs/releases/v0.2.7-发布说明.md)。
- 修正进程回收回归测试与后台清理的时序，保留最终零残留、零僵尸断言，并缩减模拟大输出的调试日志。
- `v0.2.6` 的发行回归被上述测试时序问题阻断，未完成发行；保留原标签，改用新标签 `v0.2.7`。

### v0.2.6（2026-11-12，未完成发行）

- 更新说明按标题、列表、代码和链接格式显示；展开时读取正式发布正文，公共 API 限流时可从对应发行标签读取后备说明。
- 修复更新说明展开后裁掉正文开头的问题，加入限高滚动阅读区；加载失败可重试，后续检查保留已加载正文。
- 整理更新页的信息分组与加载状态，统一概览图标，完善本地内容入口的悬停、按下和键盘交互。
- 清理过期过程文档和测试副产物，保留维护指南、接口、发布说明及历史资料索引。详见 [v0.2.6 发布说明](docs/releases/v0.2.6-发布说明.md)。

### v0.2.5（2026-11-11）

- 修复 Ubuntu 22.04/GCC 11 的离线符号目录编译兼容性；`v0.2.4` 未完成发行，保留原标签，本轮正式分发改用 `v0.2.5`。
- 在八个设置模块内加入快捷短语管理、临时英文、按输入置顶候选、离线拆字查字和计算器；新增成对标点、智能下划线、按应用输入模式及撤销重选。
- 复用 Fcitx 简繁转换；符号支持离线搜索、分类和收藏，剪贴板支持搜索及独立收藏，清空历史保留收藏。
- 修复中文候选抢占 `foo_bar`、括号内选词后重复闭合、实体撤销快捷键被修饰键提前取消，以及失焦把格式化拼音意外写入正文的问题。
- 修复简繁模块加载时的引擎启动错误；明确语境下保留正音候选竞争力，同时保留标准模糊音的明确选择学习。
- 升级沿用原渠道并保留用户数据；功能入口、兼容边界与验证范围见 [v0.2.5 发布说明](docs/releases/v0.2.5-发布说明.md)。

### v0.2.3（2026-11-10）

- 汇总下述 v0.2.2 候选的客户端动效、焦点边框、鼠标点击和原生更新修复。
- 补齐 CI 与发行构建的 Python、CA 证书依赖，修正 Ubuntu 22.04 证书目录延迟加载被误判为证书缺失的问题；保留 HTTPS 证书校验。
- 详细范围与安装说明见 [v0.2.3 发布说明](docs/releases/v0.2.3-发布说明.md)。

### v0.2.2 候选（2026-11-09，未发布）

- 新增主题揭幕、候选预览、导航选中、折叠展开、搜索定位与保存反馈动效；遵循系统动画偏好，高对比主题直接切换。
- 协调七套客户端主题，保留九套候选配色的独立选择；统一开关、控件高度与文字层次。
- 修复透明动效层挡住鼠标点击的问题，补充真实鼠标事件下的导航、菜单、放弃与保存验证。
- 检查更新无需管理员密码；发现新版后可在客户端内下载并按安装渠道更新，改善失败提示、渠道识别与升级引导排版。
- 详细范围及安装说明见 [v0.2.2 发布说明](docs/releases/v0.2.2-发布说明.md)。

### v0.2.1（2026-11-09）

- 独立离线语境模型改善冷启动同音词和单字排序，保留主模型解码与个人学习；修复退格学习后丢失当前前文。
- 修复正常学习“设置”后抢占 `shuzi` 首选的问题，通用词频与当前拼音下的明确纠错意图分开。
- 保持八页结构，更新客户端交互、成套主题与候选轮廓；检查更新由明确操作触发缓存刷新，状态与错误反馈统一。
- Ubuntu 24.04 / GNOME X11 的 Qt6 实际输入、选词、连续输入及退格补字通过；详细变化、性能代价和未覆盖范围见 [v0.2.1 发布说明](docs/releases/v0.2.1-发布说明.md)。安装资产见 [v0.2.1 Release](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/releases/tag/v0.2.1)。

### v0.2.0 (2026-11-09)

- 全拼、简拼之外新增小鹤和自然码双拼、可配置模糊音；改善内部拆音、冷候选续取和学习词参与整句解码。
- 八页设置客户端采用中性浅色设计，补齐空状态、搜索反馈、首次启用引导与 GNOME 面板诊断；字体、间距和配色可配置。
- GNOME 原生 Wayland 候选面板支持外观热更新，修复已有窗口焦点恢复，概览搜索改用原生异步输入；剪贴板持久化移出输入线程。
- 本轮集中验证、实际桌面输入和干净源码安装已完成相应检查；正式 Ubuntu 0.1.25 客户端已通过原 APT 源升级至 0.2.0，配置、个人词典和学习数据保留。两项冷启动语境首选仍未达标，长期日用效果继续观察。详见 [v0.2.0 发布说明](docs/releases/v0.2.0-发布说明.md)。

[v0.2.0 已正式发布](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/releases/tag/v0.2.0)，官网及签名 APT/DNF 软件源已同步上线。

### v0.1.25 (2026-11-02)

- 修复“子代理”等冷词的全拼、混拼召回和部分候选的原始输入消费范围，补充离线 AI 术语；长句“那你继续说吧”加入首选及真实空格提交回归。保持 `zdl` 默认“战斗力”及原单音节防污染约束。
- LMDB 提交序号读取改用环境已提交事务信息，避免无意义的只读事务和读槽耗尽时的漏报；200,000 词条与原生性能门限保留。
- 设置客户端自动修复旧用户应用项中的通用键盘或失效 ModernIME 图标，保留自定义图标及启动命令；修复启用签名源后普通用户检查更新误报缓存不可用的问题，DNF 更新指引与执行参数强制刷新元数据。
- 更新页采用“检查更新 → 复制升级命令 → 在终端执行”的流程。程序文件更新后需重启 Fcitx5 才会加载新插件。
- 发布说明见 [v0.1.25](docs/releases/v0.1.25.md)；已在 openEuler 24.03 LTS-SP4 上经正式 DNF 源从 0.1.17 升级至 0.1.25，并核对客户端更新状态、图标、新插件实际加载及 11 项真实输入；范围和告警见[发布与 openEuler 验收记录](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/blob/a44f9ac71241130e50c207340fd53133d4372b67/docs/v0.1.25-%E5%8F%91%E5%B8%83%E4%B8%8EopenEuler%E5%9C%A8%E7%BA%BF%E5%8D%87%E7%BA%A7%E9%AA%8C%E6%94%B6%E8%AE%B0%E5%BD%95.md)。


### v0.1.24 (2026-10-30)

- **单音节模糊音算法防污染治理与反向回归闭环（AP01/AP02）**：在 CandidateRanker 准入入口对单音节非精确匹配候选增加明确纠正事实约束，防止通用高频词（如 `le->了`）跨读音夺取精确首选（如 `ne->呢`、`nong->弄`、`si->四`）；保留多音节模糊词学习（如 `zongwen->中文`）与用户显式纠错习惯。新增 7 项系统级反向回归用例，完成日常使用 10 大领域 30 项情景的三轮独立复验（90/90 全量 100% 通过）。
- **分片召回索引预建与并发修剪时延加固**：在 `LearningSnapshotShard::consolidate()` 重置分片后即刻预建召回索引，避免将全分片重构阻塞推迟至召回查询热路径，将峰值召回延迟降低 98.5%（从 29.4ms 压降至 0.45ms），彻底消除并发写入与修剪场景下的延迟尖峰。
- **核心架构升级与 200,000 规模容量突破**：引入 LMDB 内存映射零拷贝检索引擎，实现 200,000 条词条满额容量底线不降规；有序索引与 Range Cursor 检索耗时压降至 2~4 μs；200k 规模写入链路 P99 达 332.92 μs（门限 < 5,000 μs），Max 达 624.69 μs（门限 < 30,000 μs），快照释放开销显式度量仅 0.09 μs。
- **客户端运行时可靠性加固**：彻底消除 GTK UI 主循环在状态检测时的卡顿，引入无锁轻量级异步心跳机制；统一 `PackagePolicy` 管理多渠道（script/deb/rpm）软件策略，杜绝跨渠道状态撕裂。
- **全生命周期安装安全防护**：全面重构安装、卸载与渠道迁移流程（`install.sh` / `modernime-migrate-channel` / `modernime-data-guard`）；实现前置备份真实故障立时阻断（如 exit 74）、多层嵌套用户目录保护消除 `rm -rf` 风险、目录权限（0751）与纳秒级时间戳（mtime）物理精确还原。
- **自动化测试与独立审计**：历经九轮独立复验闭环全部缺陷（V01~V10 与 R3~R9）；CTest 全量 79/79 Passed (100%)、GTest 168/168 Passed (100%)、强契约 38/38 Passed、7 重包仓库门禁与沙箱生命周期测试 100% 通过。
- 完整发布说明见 [v0.1.24](docs/releases/v0.1.24.md)。

### v0.1.23 (2026-10-25)

- **停止 Ubuntu 22.04 / Debian 12 支持**：发布门禁只保留 Ubuntu 24.04、openEuler RPM 与便携归档；APT 软件源只保留 `noble` 套件，官网下载区与 README 兼容矩阵同步移除旧选项。源码构建与便携包（glibc ≥ 2.34）继续支持其它发行版。
- **简拼被学习单字越组劫持修复（ALG-RANK）**：模糊音组间晋升把“简拼段数”误当“音节数”，使学习过的单字「你」(ni) 在 `nh` 下越过 trusted 简拼「你好」。修复后晋升仅作用于全拼输入；全拼模糊音学习上位（`zongwen→中文`）与单音节行为不变。新增模型无关回归 `LearnedSingleCharCannotHijackAbbreviationInput`。
- **功能内容同 v0.1.20**：高频易错音内联读音提示（卡qiǎ住）、简拼部分消费范围修复、读音提示跨 fcitx5 链路传递修复，以及 2026-10-24 容错专项的模糊音/变体召回改进。
- 完整发布说明见 [v0.1.23](docs/releases/v0.1.23.md)。

### v0.1.22 (2026-10-25，未发布)

- **简拼被学习单字越组劫持修复（ALG-RANK）**：定位并修复上述根因；本标签因发布门禁调整未产出资产，功能由 v0.1.23 正式发布。
- 完整发布说明见 [v0.1.22](docs/releases/v0.1.22.md)。

### v0.1.21 (2026-10-25，未发布)

- **发布门禁修复尝试（未通过）**：完成遗产模型基线标定（旧模型「试/键」索引 6、「破折号」索引 16，现代模型保持前 5 与索引 0），但 CI 仍在 Ubuntu 22.04 失败——真实根因是简拼输入被学习单字越组劫持，见 v0.1.22。本标签未产出 Release。
- **功能内容与 v0.1.20 一致**：高频易错音内联读音提示（卡qiǎ住）、简拼部分消费范围修复、读音提示跨 fcitx5 链路传递修复，以及 2026-10-24 容错专项的模糊音/变体召回改进。
- 完整发布说明见 [v0.1.21](docs/releases/v0.1.21.md)。

### v0.1.20 (2026-10-25，未发布)

- **高频易错音内联读音提示（卡qiǎ住）**：把多音字词记混读音时自动教学——输入 `kazhu`（`卡` 记成 kǎ），首选以「卡qiǎ住」形式在字后内联标注规范读音 qiǎ（《现代汉语词典》第七版）；离线词表收录 卡住/角色(jué)/睡觉(jiào)/银行(háng)/说服(shuō)/血液(xuè)/粗犷(guǎng) 等 32 个高频易错音词，逐字经 Unicode Unihan 校验随仓库发布。读音输入正确（`qiazhu`）、简拼（`kzhu`）与错位拼不打扰；提示只改展示，不影响候选排序、身份与学习。
- **简拼部分消费范围修复**：修复多音节简拼下原生候选冒充全消费的问题（实测 `z'm'hui'shi` 曾因高频学习的「怎么」越过整句篡位），全消费整句「怎么回事」重回首选，学习前缀词以真实部分消费居次席，选中后未消费后缀正确保留。
- **读音提示跨 fcitx5 链路传递修复**：候选展示字段完整穿过 Provider→引擎→fcitx5 候选列表→UI 重建全链路，修复实机候选条不显示读音提示的问题（新增跨链路回归断言）。
- **简拼/模糊音与学习链路强化（2026-10-24 容错专项）**：近音变体召回（`baoyan→表演`、`lui→六`）、换位+简拼混合修复（`wiesm→为什么`）、模糊音组间压制修复（`zongwen` 经学习可升首）、提交后空有效窗口不再误扣词频；新增不变量矩阵 #47~#50。
- 验证：全量 CTest 79/79；双套件隔离冒烟 33,787 次真实提交全绿（0 篡位，宿主学习库字节级零变化）；击键延迟 P50 约 5.7ms / P99 约 12.2ms，与上一版持平。
- 完整发布说明见 [v0.1.20](docs/releases/v0.1.20.md)。

### v0.1.19 (2026-10-22)

- **GNOME Shell Overview (Super 键概览搜索栏) 中文输入与候选框深度支持**：彻底解决在 GNOME Shell 46+ 环境下按下 Super 键后 Overview 概览搜索栏中中文输入法无法调出候选框的问题。系统内置集成 `kimpanel@kde.org` 原生 Clutter 扩展资产，通过 `/org/kde/impanel` 协议直接在 GNOME Shell 舞台内部实时渲染跟随光标的候选框。
- **会话扩展集成（历史实现）**：增加用户目录复制、schema 编译和启用尝试。2026-11-08 审计确认旧实现会覆盖已有副本且忽略启用失败，不能将该版本描述为保证无缝激活；当前保护和状态语义见上文会话初始化说明。
- **安装目录扩展清单（历史范围）**：将 prefix 内的扩展资产纳入安装清单。2026-11-08 隔离验收确认旧版卸载会遗留用户副本；当前受管副本清理与 native 包边界见上文卸载说明。
- **打包流水线与测试门禁适配**：适配 DEB/RPM 打包逻辑与包仓库门禁测试 (`verify_package_repo_gate.sh`)、升级安装回退验证 (`verify_release_install_upgrade.sh`)，保障一键升级与系统包管理器升级链路绝对稳固。
- 完整发布说明见 [v0.1.19](docs/releases/v0.1.19.md)。

### v0.1.18 (2026-10-21)

- **消除英文静态前缀补全 128 条截断缺陷**：重构 `core/src/english_dictionary.cpp`，移除字母序 128 条硬截断，对当前前缀的全部词条按长词/高频/词性权重多维度评分排序后截取 Top-3，彻底解决 `con-`、`trans-`、`pro-` 等多词前缀下高频词被字母序早早截断的问题（例如 `configuration`、`translation`、`protocol` 顺畅入选）。
- **放宽 3 字母前缀英文单词补全门槛与输入预测**：在 `algorithm/pinyin/src/pinyin_candidate_provider.cpp` 中放宽英文候选提取门槛，允许如 `app`、`con`、`pro` 等 3 字母有效前缀正常触发长词英文补全。
- **拼音词典路径自愈机制**：增强 `algorithm/pinyin/src/pinyin_shared_resources.cpp`，在标准路径未找到系统或用户词典时自动回退扫描 `/usr/share/modernime/pinyin/`、`~/.local/share/modernime/pinyin/` 等多重路径，杜绝词典缺失导致的召回降级。
- **候选条分页提示（历史功能，2026-10-24 撤销）**：按用户要求移除右侧页码与箭头及其占位；原有分页和选词方式保持。
- **纯声母简拼技术词中英跨维度智能仲裁**：在 `algorithm/pinyin/src/candidate_composition.cpp` 引入纯声母/缩写跨领域仲裁，当输入 `pyt` 时第一位保持高质量中文候选（如「普通话/拼音/平台」），第二位精准保留首位高频技术英文词（如 `python`），兼顾中文习惯与程序员技术词打字流畅度。
- **外部词频对数平滑与导入保护**：在 `tools/settings/data_controller.cpp` 引入 `normalizeImportedWeight` 对数平滑算法，对导入的外部用户词库原始频次进行科学归一化，防止外部畸高频次冲击并破坏本地学习衰减体系。
- 完整发布说明见 [v0.1.18](docs/releases/v0.1.18.md)。

### v0.1.17 (2026-10-19)

- **Ubuntu 22.04 LTS (Jammy) 测试断言解耦与透明度强化**：将 `pinyin_quality_test` 与 `pinyin_daily_simulation_test` 中技术词条「调优」在 Jammy 低版本 LibIME 语言模型下的严格等号断言解耦为上限区间断言（`<= 15`），并在断言失败时精确输出实际排位数值，彻底杜绝跨平台因 LibIME 底层次选细微顺位差异导致的假阳性构建阻断；完整保留 10 次选词提升至首位（Rank 0）与不可变快照持久化契约。
- **全平台构建与签名包**：Ubuntu 24.04 DEB、Ubuntu 22.04 DEB、openEuler 24.09 RPM 及 Linux 便携归档全线通过自动化门禁与签名发布。
- 完整发布说明见 [v0.1.17](docs/releases/v0.1.17.md)，架构验收详情见 [架构整改最终验收报告](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/blob/535fbb3df9f78de553584e6d00d2bdc29ba7dacc/docs/%E6%9E%B6%E6%9E%84%E6%95%B4%E6%94%B9%E6%9C%80%E7%BB%88%E9%AA%8C%E6%94%B6%E6%8A%A5%E5%91%8A.md)。

### v0.1.16 (2026-10-19，线上门禁未通过)

此标签未生成正式 Release，Ubuntu 22.04 门禁发现 Jammy LibIME 词库实际排位与写死预期不匹配问题；保留原标签，修复通过后以 v0.1.17 发布。

- **Ubuntu 22.04 LTS (Jammy) 测试断言校准**：校准 `pinyin_quality_test` 与 `pinyin_daily_simulation_test` 中技术词条「调优」在 Jammy 低版本 LibIME 语言模型与全新确定性决胜排序管线下的冷启动基线顺位（第 8 位预期，需解耦）。
- **编译器与低版本发行版移植性增强**：补齐 `core/include/modernime/core/learning_writer.h` 中缺失的标准头文件 `#include <optional>`，彻底解决 Ubuntu 22.04 LTS 及 GCC 11 等基础环境下的编译依赖问题。
- **架构重构与性能整改**：全面完成 T01~T15 架构技术债整改。设置客户端数据异步加载与 GTask 失活令牌防护，GTK 大列表分批空闲渲染（4ms/200行让出机制，彻底解决大规模词库加载导致的界面冻结），重构现代化 SettingsShell 与分页交互。
- **存储与计数轻量化**：实现存储层 SQL COUNT(*) 与 LMDB 独立轻量计数，消除每次查询词条总数时反序列化全量快照的高额开销；规范缓存读事务生命周期。
- **重大稳定性与并发安全闭环**：
  - 彻底修复 LMDB 只读事务环境切换生命周期回归（R1 闭环）；
  - 消除子进程分叉与退出时 atfork 回调重复析构父进程继承队列导致的崩溃风险，采用隔离 fresh exec（R2 闭环）；
  - 消除 LMDB 换库路径下的锁序反转（G4-L1 闭环，保证旧环境在锁外安全析构，消除 TSAN 锁序环）；
  - 经受完整 ASAN/UBSAN 内存安全及 TSAN 136 项高并发死锁检测，全部退出码 0。
- **安装生命周期与事务回滚**：统一安装生命周期状态机，完善多进程安全写入、原子替换与损坏自动回滚，确保升级与卸载的完全对称与幂等。
- **中文命名与双向规范**：全面落实中文文档命名与 Git 提交规范，保持 27 项双向兼容软链接与文档映射，保留历史追溯性。
- **自动化全量验收与真实桌面点验**：通过 G0~G5 及 G7 强契约检查器自动化全量门禁；在真实 GNOME 桌面环境下完成打字选词、翻页、热重载与会话加载验证，用户体验确认正常。
- 完整发布说明见 [v0.1.16](docs/releases/v0.1.16.md)，架构验收详情见 [架构整改最终验收报告](https://github.com/sunshine134679/fcitx5-linux-pinyin-input-method/blob/535fbb3df9f78de553584e6d00d2bdc29ba7dacc/docs/%E6%9E%B6%E6%9E%84%E6%95%B4%E6%94%B9%E6%9C%80%E7%BB%88%E9%AA%8C%E6%94%B6%E6%8A%A5%E5%91%8A.md)。

### v0.1.13 (2026-10-15)

- **算法结构**：将中文候选链路拆为召回、统一特征计算、前缀派生、会话选择窗口与混排模块；补充特性契约、状态权限、扩展与退役指南，便于后续增删功能并保留成熟行为。
- **候选提权**：约束静态先验，重复明确选择可以越过冷门候选；`shi→试`、`jian→见/键` 纳入全局排序与物理分页验收，前缀候选读取自身学习证据。
- **个性化稳定性**：修复隐私边界、删字反馈、持久屏蔽、英语词条身份、写入事务和清空一致性；保留时间遗忘与 200,000 词容量。会话选择窗口不写磁盘，重启后仍按持久学习证据排序。
- **跨版本交付修复**：修复旧版 LibIME 英文资格判定、Fcitx 空文本测试兼容与剪贴板同时间戳重载；Debug 正确性测试与 Release 性能门禁分别执行。
- **在线源发布**：发行提交由 Release 统一部署官网与签名源，普通官网更新按不可变触发 SHA 部署并保留全部软件源文件，防止重复部署和分支推进竞态。
- **性能与交付**：学习快照改为 512 分片；本地 200,000 词新词学习加召回 P99 为 2.72 ms。发行构建校验 GTest、Benchmark 与安装测试已注册并实际运行；同步更新官网版本与签名 APT/DNF 更新源。
- 验证：63 项 CTest 通过、3 项需图形会话的 GTK 测试跳过；其中 GTest 64/64 通过；隔离全新克隆安装卸载通过。尚未验证真实桌面打字与跨 DPI 显示。
- 发布与在线更新维护流程见 [RELEASE_MAINTENANCE.md](docs/RELEASE_MAINTENANCE.md)。
- 完整发布说明见 [v0.1.13](docs/releases/v0.1.13.md)，架构与使用回放见 [算法架构](docs/ALGORITHM_ARCHITECTURE.md)、[候选链路](docs/CANDIDATE_PIPELINE_ARCHITECTURE.md)、[模拟体验记录](docs/ALGORITHM_USAGE_SIMULATION_2026-10-15.md)。

### v0.1.12 (2026-10-15，发行门禁未通过)

此标签未生成正式 Release，Ubuntu 22.04 门禁发现兼容性问题；保留原标签，修复通过后以 v0.1.13 发布。以下为该标签的算法变更记录。

- **算法结构**：将中文候选链路拆为召回、统一特征计算、前缀派生、会话选择窗口与混排模块；补充特性契约、状态权限、扩展与退役指南，便于后续增删功能并保留成熟行为。
- **候选提权**：约束静态先验，重复明确选择可以越过冷门候选；`shi→试`、`jian→见/键` 纳入全局排序与物理分页验收，前缀候选读取自身学习证据。
- **个性化稳定性**：修复隐私边界、删字反馈、持久屏蔽、英语词条身份、写入事务和清空一致性；保留时间遗忘与 200,000 词容量。会话选择窗口不写磁盘，重启后仍按持久学习证据排序。
- **性能与交付**：学习快照改为 512 分片；本地 200,000 词新词学习加召回 P99 为 2.72 ms。发行构建校验 GTest、Benchmark 与安装测试已注册并实际运行；同步更新官网版本与签名 APT/DNF 更新源。
- 验证：63 项 CTest 通过、3 项需图形会话的 GTK 测试跳过；其中 GTest 64/64 通过；隔离全新克隆安装卸载通过。尚未验证真实桌面打字与跨 DPI 显示。
- 发布与在线更新维护流程见 [RELEASE_MAINTENANCE.md](docs/RELEASE_MAINTENANCE.md)。
- 完整发布说明见 [v0.1.12](docs/releases/v0.1.12.md)，架构与使用回放见 [算法架构](docs/ALGORITHM_ARCHITECTURE.md)、[候选链路](docs/CANDIDATE_PIPELINE_ARCHITECTURE.md)、[模拟体验记录](docs/ALGORITHM_USAGE_SIMULATION_2026-10-15.md)。

### v0.1.11 (2026-10-14)

- **候选排序与智能学习**：引入休眠衰减机制解除高频单字过度锁定，支持前后鼻音容错（`en/eng`、`in/ing`、`an/ang`）个性化学习，闭环退格删除负反馈（降低误选词频），并解耦中英仲裁标识与优先拼音前缀召回。
- **个人词典**：添加词条以常用词、人名或专业名词为入口，自动建议拼音并允许手动修正，普通添加无需填写排序权重。
- **客户端显示**：剪贴板紧凑预览、按需展开，修复窗口底部圆角；更新页展示系统授权失败的具体原因与终端操作入口，修复 DNF 已安装最新版本时误报离线。
- **安装维护**：便携包安装器内置自身版本，避免缺少源码或读取无关 CMake 缓存而记录错误版本；临时目录未指定前缀时在用户数据备份前拒绝操作；规范化旧插件迁移路径比对（采用规范真实路径），避免清理时因软链接误删运行目标文件。
- **官方网站**：提供按系统下载、安装指南与客户端 3× 高清图片，统一矢量图标与动作间距，优化候选词横向边距与选中反馈，修复图片切换、缓存版本和排版层级；与签名 APT/RPM 软件源共存。
- 完整发布说明见 [v0.1.11](docs/releases/v0.1.11.md)。

### v0.1.10 (2026-10-14)

- **设置客户端**：候选预览与实际固定栏宽分页共用布局，9 个单字候选与 7 个双字候选保持相同栏宽；增加 Shift 切换预设，优化侧栏选中颜色与动画，并整理长软件源路径、说明及升级命令。
- **稳定性与安装**：完善 Fcitx5 会话启动与恢复、配置保存、安装失败回滚和受控卸载，避免损失用户配置与学习数据。
- **在线更新**：按安装渠道选择 APT / DNF，DNF 检查限定本地缓存中的可用版本，缓存缺失时提示显式刷新；发布重试替换同版本包并保留历史版本，维持签名软件源与 Release 资产一致。
- 完整发布说明见 [v0.1.10](docs/releases/v0.1.10.md)。

### v0.1.9 (2026-10-12)

- **系统包在线升级体系正式确立**：上线标准静态 APT 与 DNF 软件源流水线，Ubuntu/Debian 采用 Deb822 `.sources` 标准配置与独立 `Signed-By` 密钥环，openEuler 采用官方 RPM/DNF 软件源配置；设置客户端支持真实包管理器检查更新与缓存有效性诊断，实际安装与升级严格交给 `apt` / `dnf` 执行，彻底杜绝输入法自杀式进程内文件热覆盖。
- **Release 发布流水线与 GitHub Pages 持久化闭环**：`v0.1.9` 作为在线 APT/DNF 仓库的首发基线版本（首次发布时仓库仅含 `0.1.9`，不支持通过在线仓库直接回退到仓库建立前的 `0.1.8`）；`release.yml` 在生成静态仓库树并部署 GitHub Pages 后，自动同步回写至 `origin/gh-pages` 分支，保证从后续版本（`v0.1.10+`）起完整保留 `0.1.9+` 历史发行包，支持客户端跨版本在线回退与锁定安装。
- **GPG 口令保护与平滑轮换支持**：全链路接入 `MODERNIME_GPG_PASSPHRASE`，私钥导入与签名自动化支持 `--pinentry-mode loopback` 与安全口令传递；支持双密钥签名 `InRelease` 与 `repomd.xml.asc`，多公钥导出至密钥环，确保客户端平滑跨越密钥轮换窗口。
- **RPM 标头完整性修复与标准 `rpmkeys -v -K` 校验**：修复 RPM 包体标头摘要结构，注入标准 `RPMTAG_PAYLOADDIGEST` (5092)、`RPMTAG_PAYLOADDIGESTALGO` (5093)，修正 SHA1/SHA256/MD5 标头标签，使 `rpmkeys -v -K` 校验（Header RSA、Header SHA256、Header SHA1、Payload SHA256、MD5）达成 100% OK，并在 openEuler 24.09 真实容器 CI 中通过真实 DNF 软件源集成测试。
- **设置客户端超时解耦与事务保护**：将包管理器刷新索引与版本升级的等待超时放宽至 300 秒（5 分钟）；超时触发前检查子进程存活状态，对仍在运行的包管理器进程不执行强制杀进程（防止中断 `dpkg`/`rpm` 事务或残留锁文件），并输出显式进程检查与恢复指引（如 `sudo dpkg --configure -a`）。
- **受控渠道迁移与事务回滚**：提供 `modernime-migrate-channel` 工具，支持从历史源码脚本安装（`channel=script`）安全迁移至系统包（`channel=deb` / `channel=rpm`），在包安装验证失败时具备自动卸载与旧版环境零损恢复能力。

### v0.1.8 (2026-10-12)

- **智能学习与 LMDB 持久化引擎**：新增 `PersonalEngine` 高性能 LMDB 存储引擎（支持 `MDB_DUPSORT` 精确游标、`MDB_SET_RANGE` 前缀游标、进程内同路径共享 `SharedLmdbHandle`、`MDB_MAP_FULL` 动态扩容与损坏备份自愈），并提供从旧版 `learning.sqlite3` 到 LMDB 的自动无损迁移；接入 Fcitx5 空格/数字键/鼠标上屏一致性学习、对数词频平滑 $\alpha \ln(\text{count}+1)$、严格半衰期指数衰减 $\tau = T_{1/2}/\ln 2$、Surrounding Text 上下文亲和加权、分段造词（如 `王→绍→龙` $\to$ `王绍龙`、`候选→栏` $\to$ `候选栏`）、以词定字（`[` 首字 / `]` 末字提取）与 `Password`/`Sensitive` 敏感输入隐私防线；新增 GoogleTest 专项测试与 50,000 词条 Google Benchmark 基准验证（热路径 P99 仅 `20~39 us`）。
- **候选排序、中英仲裁与释义展示**：将英文单词中文释义改为候选词尾内联注释展示（不再额外占用独立候选编号）；统一中英候选意图仲裁，防止预测英文抢占常用中文；扩充双元音英文白名单，保护 `food`、`need`、`tool`、`keep`、`free` 等常见英文单词免受拼音连击抗抖误删。
- **中文扩展词库扩容与质量管线**：新增中文词库扩充与多音字自动校验流水线，丰富常见人名、日常高频短语与六大专业领域术语，增加候选解码与防劫持回归测试。
- **安装、升级、回退与发布门禁加固**：安装升级时执行 SQLite WAL 在线检查点备份与 `PRAGMA integrity_check` 校验及 LMDB 自动备份（拒绝损坏库静默拷贝）；便携式二进制安装包移除构建期 CMake 版本检查以兼容 Ubuntu 22.04 免编译安装，并实现暂存载荷校验与失败事务自动回滚；补齐 DEB/RPM/Tarball 及 GitHub Actions 全平台 `LMDB` 构建与运行依赖声明，新增 Release 资产升级与卸载全链路门禁校验。

### v0.1.7 (2026-10-11)

- **安装与发行**：保护用户修改的环境、自启和桌面文件；隔离并记录会话配置块；补齐自定义前缀的数据发现环境；便携包复用源码安装与受控卸载闭环；声明离线词典编译工具及 DEB 的 Fcitx5 启动器依赖。
- **输入与候选**：修复学习简拼排序的传递性、普通组合后数字 `0` 的上屏顺序、输入总开关与激活上下文的一致性、关闭数字选词后的数字宏输入，以及兆级数字的多余零分组单位。
- **剪贴板与学习**：删除定位界面所选文本；外部清空不会被未变化的剪贴板轮询或干净保存恢复；写入重试尊重磁盘变更；SQLite WAL 清空通过只读观察连接刷新，旧失败队列不复活且保留新的学习事件。
- **验证**：Release 构建也执行测试断言，修复对象释放测试中的断言副作用；增加真实 Fcitx 元数据定位和便携词典加载回归。

### v0.1.6 (2026-10-04)
- **常用高频词汇坚守中文优先与防篡位保护**：彻底解决如 `name`（那么）、`like`（立刻）、`women`（我们）等常用高频中文词汇因低频偶发选择英文而导致英文抢占首位、挤掉中文候选的问题；建立词典正规成词防护防线，常用高频中文稳居第 1 候选，空格直接上屏中文，英文词稳定作为第 2 备选；
- **优化成词度仲裁逻辑**：严格区分真实汉语常用词汇与生僻散字拼凑（如 `date` -> “打特”，`case` -> “擦色”），生僻散字保持英文置顶上屏，常用高频词汇坚守地道中文直出。

### v0.1.5 (2026-10-04)
- **快捷键游戏化录制**：设置客户端新增 `ModernimeKeyGrabber` 按键捕获组件，点击「录制」后直接敲击键盘组合键（如 `Control_L+space`、`Alt_L+space` 等）即刻录制，支持 Esc 随时取消与一键「恢复默认」，彻底终结手动输入键名字符串的繁琐体验；
- **openEuler / RPM 系发行版全面适配**：系统化解决 openEuler 24.03 SP4 / 24.09 部署缺陷（P0-1 ~ P2-7），全面通过跨平台验证；
- **动态语言模型与词典探测引擎**：自适应探测 `/usr/lib64/libime/`（openEuler / Fedora / RHEL）、Debian multiarch、Arch `/usr/share/libime/` 及环境变量覆盖，并输出显式诊断日志，彻底消除语言模型未命中的静默降级；
- **安装器智能化跨平台适配**：`install.sh` / `uninstall.sh` 自动感知 `lib`/`lib64` 插件目录，支持免 root 用户级安装与系统级 `/usr` 安装（`./install.sh /usr`）；
- **全自动化桌面会话与环境变量注入**：`install.sh` 自动为 LightDM / UKUI / X11 / XFCE 等非 systemd-user 托管会话注入 `~/.xprofile`（配备保护块），并在安装完成时打印高亮环境变量指引；
- **状态栏托盘依赖与编译预警健全**：RPM spec 与 GitHub CI 补齐 `libappindicator-gtk3-devel` 依赖，ui 编译缺失 appindicator 时输出显式 CMake 警告；
- **安装逃生开关**：支持 `MODERNIME_SKIP_TESTS=1`，助力在精简容器或受限环境中极速完成安装部署。

### v0.1.4 (2026-10-03)
- **英文单词中文释义候选**：当第 1 候选为英文单词（含纯英文与前缀补全）时，自动在第 2 位插入简明中文释义；基于 2.56 MB ECDICT 紧凑二进制词典与 `mmap` 二分查找，纯离线零开销；
- **设置客户端释义开关**：Bento 设置客户端「输入体验」页面新增「英文单词中文释义候选」开关，支持搜索关键字快速定位与即时热重载。

### v0.1.3 (2026-09-29)
- **极速击键五阶全维度智能拼音容错引擎**：双手交替换位、介音反转还原、高频口语长句防截断守护，首位英文乱码污染清零；
- **实时配置热重载与环境自适应**。

### v0.1.2 (2026-09-27)
- **五阶智能拼音容错与高频口语长句防劫持**。

### v0.1.1 (2026-09-25)
- **极致击键延迟优化与多发行版打包支持**。

### v0.1.0 (2026-09-23)
- **ModernIME 首次发布**：现代化 Fcitx5 拼音输入法引擎、Bento 仪表盘 GTK3 设置客户端、剪贴板历史、离线扩展词库与多发行版打包支持。

---

## 核心算法演进与体验防退化规范

ModernIME 针对拼音切分、中英防抢占、艾宾浩斯时间遗忘衰减、光标上下文感知、分段自动造词、以词定字及超大容量个人词库管理，制定了严格的算法演进与体验保障底线。

每次更新输入法算法前，必须查阅：
📖 **[ModernIME 算法演进、打字体验与防退化规范手册](docs/ALGORITHM_EVOLUTION.md)**

该文档详细记录了每一项算法特性的数学模型、给用户实际打字体验带来的改变、以及“不可退化不变量矩阵”，确保后续每一次算法迭代绝不破坏、不覆盖历史积累的优秀体验。

## 故障排查

- CMake 提示找不到 `Fcitx5Core`、`LibIMEPinyin`、`libime_pinyindict`、`libime_slm_build_binary` 或 GTK3：确认已安装上面的开发包，然后重新执行 `./install.sh`；
- `fcitx5-remote` 没有输出：没有输入焦点时 `-n` 可为空；先运行 `fcitx5-remote` 检查状态，在普通用户的图形与 DBus 会话中执行 `modernime-session-init` 恢复启动和配置。仍失败时从终端运行 `fcitx5 -D` 查看启动诊断；
- 设置客户端找不到：直接运行 `~/.local/bin/modernime-settings`，并确认 `~/.local/share/applications/modernime-settings.desktop` 存在；
- 在 SSH、容器或无桌面的终端安装：这是受支持的，安装脚本会跳过 Fcitx5 自动启动；回到图形会话后手动启动 Fcitx5 即可。
