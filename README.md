# mmcw

一个用 C 编写的、类似 Cargo 的 C/C++ 项目管理器。

它解决的是这个问题：写 C 时想快速新建一个能直接编译运行的项目，却要手动建目录、写 `main.c`、写 Makefile、处理头文件依赖。`mmcw` 把这些步骤压缩成两条命令：

```sh
mmcw new hello
cd hello
mmcw run
```

## 功能

- `mmcw new <name>`：生成完整的 C 或 C++ 项目骨架。
- `mmcw run`：在任意子目录自动定位项目，增量编译后直接运行。
- `mmcw build`：只编译不运行，支持 `--release`。
- `mmcw clean`：删除 `.mmcw/` 构建产物。
- 递归发现 `src/` 下的源文件。
- 通过编译器生成的 `.d` 文件追踪头文件依赖，头文件改动后会正确重编。
- 编译命令、编译选项或源文件列表变化时，会保守地触发完整重建。
- 使用 `fork` + `execvp`（Unix）或 `CreateProcessW`（Windows）调用编译器和程序，不经过 shell，路径中有空格也不会拼接出错。
- 生成的 `Makefile` 可以脱离 `mmcw` 使用。

当前版本：`0.1.0`。

## 构建与安装

Linux/macOS 源码构建依赖：GCC/Clang、GNU Make，不需要第三方库。

```sh
cd mmcw
make
```

当前目录下会得到 `./mmcw`。Windows 源码构建需要 MinGW-w64（MSYS2 或 w64devkit）：

```sh
make EXEEXT=.exe CC=gcc
```

安装到系统路径：

```sh
sudo make install
```

默认安装到 `/usr/local/bin/mmcw`，同时安装 man 手册、README 和许可证。安装后可以直接：

```sh
man mmcw
```

也可以装到用户目录：

```sh
make install PREFIX="$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
```

## 预编译安装包

`dist/` 下包含四个平台的安装包：

| 平台 | 文件 | 说明 |
| --- | --- | --- |
| Arch Linux x86_64 | `mmcw-0.1.0-1-x86_64.pkg.tar.zst` | pacman 包 |
| Windows 10+ x86_64 | `mmcw-0.1.0-windows-x86_64.zip` | 便携版 + PowerShell 安装脚本 |
| macOS 11+ Universal | `mmcw-0.1.0-macos-universal.tar.gz` | Intel + Apple Silicon |
| Linux x86_64 | `mmcw-0.1.0-linux-x86_64.tar.gz` | 通用 glibc 便携包 |

所有文件的 SHA-256 在 `dist/SHA256SUMS`：

```sh
cd dist
sha256sum -c SHA256SUMS
```

### Arch Linux

```sh
sudo pacman -U dist/mmcw-0.1.0-1-x86_64.pkg.tar.zst
mmcw new hello
cd hello
mmcw run
```

包内包含 `/usr/bin/mmcw`、man 手册、README 和 MIT 许可证。

### Windows

要求 Windows 10/11 64 位，并为 `mmcw run` 准备一个在 `PATH` 中的
GCC/MinGW（MSYS2 的 `mingw-w64-x86_64-gcc` 或 w64devkit）。

1. 解压 `mmcw-0.1.0-windows-x86_64.zip`。
2. 双击 `install-windows.cmd`，或运行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\install-windows.ps1
```

默认安装到 `%LOCALAPPDATA%\Programs\mmcw`，并把该目录加入用户 `PATH`。
重新打开终端后：

```bat
mmcw version
mmcw new hello
cd hello
mmcw run
```

也可以不安装，直接运行解压目录里的 `mmcw.exe`。

`mmcw.exe` 未做 Authenticode 签名，SmartScreen 可能提示风险；正式分发时应使用你自己的代码签名证书。

### macOS

要求 macOS 11 或更新。`mmcw run` 需要 Xcode Command Line Tools 提供的
`cc`/`c++`（`xcode-select --install`）。

```sh
tar -xzf dist/mmcw-0.1.0-macos-universal.tar.gz
cd mmcw-0.1.0-macos-universal
./install-macos.sh
```

默认安装到 `~/.local/bin/mmcw`，并安装 man 手册。安装脚本会对通用二进制做
ad-hoc 签名：

```sh
codesign --force --sign - ~/.local/bin/mmcw
```

Apple Silicon 至少需要这一步签名。正式分发应改用 Developer ID 签名并公证。
如果没有把 `~/.local/bin` 加入 `PATH`：

```sh
export PATH="$HOME/.local/bin:$PATH"
```

### Linux 通用包

适用于 glibc 的 x86_64 Linux（不限于 Arch）：

```sh
tar -xzf dist/mmcw-0.1.0-linux-x86_64.tar.gz
cd mmcw-0.1.0-linux-x86_64
./install-linux.sh
```

默认安装到 `~/.local/bin/mmcw`。系统级安装：

```sh
sudo PREFIX=/usr/local ./install-linux.sh
```

### 打包

重新生成全部平台安装包：

```sh
./packaging/build-all.sh
```

也可以单独构建：

```sh
./packaging/build-package.sh          # Arch pacman 包
./packaging/build-windows.sh          # Windows ZIP
./packaging/build-macos.sh            # macOS Universal tar.gz
./packaging/build-linux-portable.sh   # Linux tar.gz
```

打包脚本变量集中在 `packaging/common.sh` 和各脚本顶部：

```bash
PKGNAME=mmcw
PKGVER=0.1.0            # 从 src/version.h 读取
PKGREL=1
WIN_ARCH=x86_64
MACOS_MIN=11.0
LINUX_ARCH=$(uname -m)
MINGW_CC=/path/to/x86_64-w64-mingw32-gcc
ZIG=/path/to/zig
```

Arch 包的版本、依赖和安装路径仍集中在 `packaging/PKGBUILD`：

```bash
pkgname=mmcw
pkgver=0.1.0
pkgrel=1
arch=('x86_64')
depends=('glibc')
makedepends=('gcc' 'make')
```

源码构建的跨平台目标：

- Linux/macOS：`make`，使用系统 `cc`/`c++`
- Windows：`make EXEEXT=.exe CC=gcc`，或直接使用预编译 ZIP

## 命令

### 新建项目

```sh
mmcw new <name>
```

选项：

| 选项 | 说明 |
| --- | --- |
| `-l, --lang <c\|cpp>` | 项目语言，默认 `c` |
| `--std <std>` | 语言标准，C 默认 `c17`，C++ 默认 `c++17` |
| `--no-git` | 不执行 `git init` |
| `-h, --help` | 显示帮助 |

示例：

```sh
mmcw new hello
mmcw new my-app --lang cpp --std c++20
mmcw new libdemo --lang c --std c11 --no-git
```

默认会像 `cargo new` 一样执行 `git init`，并生成 `.gitignore`。

生成的结构：

```text
hello/
├── .gitignore
├── Makefile
├── README.md
├── include/
│   └── hello.h
├── src/
│   └── hello.c
└── mmcw.toml
```

C++ 项目会把 `.h`/`.c` 换成 `.hpp`/`.cpp`。

### 运行

```sh
mmcw run
mmcw run -- Alice
mmcw run --release
mmcw run --release -- --help
```

`mmcw run` 会从当前目录开始向上查找 `mmcw.toml`，因此可以在项目的任意子目录里执行。第一个非选项参数开始，后面的内容都会传给程序；也可以用 `--` 明确分隔。

程序的工作目录是你执行 `mmcw run` 时所在的目录，和 Cargo 的行为一致。

### 构建

```sh
mmcw build
mmcw build --release
```

产物位置：

- 调试构建：`.mmcw/debug/<name>`（Windows 为 `<name>.exe`）
- 发布构建：`.mmcw/release/<name>`（Windows 为 `<name>.exe`）

`--release` 会使用 `-O2 -DNDEBUG`；调试构建会带 `-g`。

### 清理

```sh
mmcw clean
```

只删除当前项目的 `.mmcw/`，不会动源码，也不会动生成 Makefile 产生的 `build/`。

## 项目清单

`mmcw.toml` 使用很小的 TOML 子集：

```toml
[package]
name = "hello"
version = "0.1.0"
language = "c"
standard = "c17"
```

字段说明：

- `name`：项目名和最终可执行文件名。只允许 ASCII 字母、数字、`_`、`-`，最长 64 个字符。
- `version`：项目版本，会显示在编译状态里。
- `language`：`c` 或 `cpp`（也接受 `c++`/`cxx`）。
- `standard`：传给编译器的 `-std=` 值。

`mmcw` 只读取 `[package]` 段；其他段和未知字段会被忽略，方便以后扩展。

## 构建规则

1. 根据 `language` 扫描 `src/` 下的源文件：
   - C：`*.c`
   - C++：`*.cpp`、`*.cc`、`*.cxx`、`*.C`、`*.c++`
2. 如果存在 `include/`，自动添加 `-Iinclude`。
3. 每个源文件独立编译到 `.mmcw/<profile>/obj/...`，并使用 `-MMD -MP` 生成依赖文件。
4. 如果对象文件缺失、源文件更新、任一被包含的头文件更新，则重编该对象。
5. 所有对象文件重新链接为 `.mmcw/<profile>/<name>`。
6. 把编译器、编译选项、链接选项和源文件列表写入 `.mmcw/<profile>/.fingerprint`。指纹变化时全量重编，避免“改了编译选项却还在用旧对象”的问题。

默认警告选项为 `-Wall -Wextra -Wpedantic`。

## 环境变量

和 Make 的习惯一致：

| 变量 | 作用 |
| --- | --- |
| `CC` | C 编译器，默认 `cc`，可以包含参数，如 `ccache gcc` |
| `CXX` | C++ 编译器，默认 `c++` |
| `CPPFLAGS` | 预处理器选项，C/C++ 都使用 |
| `CFLAGS` | C 编译选项 |
| `CXXFLAGS` | C++ 编译选项 |
| `LDFLAGS` | 链接器选项，放在对象文件之前 |
| `LDLIBS` | 链接库，放在对象文件之后 |

示例：

```sh
CC=clang CFLAGS="-O2 -march=native" mmcw run --release
CXX=clang++ CXXFLAGS="-fsanitize=address -g" mmcw run
```

注意：修改这些变量会改变构建指纹，因此下一次构建会全量重编，这是预期行为。

## 生成的 Makefile

项目里的 `Makefile` 是给不想依赖 `mmcw` 的场景准备的。头文件目录通过 `CPPFLAGS` 传入，因此即使外部设置了 `CFLAGS`，`-Iinclude` 也不会丢失：

```sh
make
make run
make clean
```

`mmcw` 自己使用 `.mmcw/`，不会调用生成的 Makefile；两边产物互不干扰。

## 开发

```sh
make test
```

Linux 测试脚本会覆盖：

- C/C++ 项目生成
- 默认 Git 初始化和 `--no-git`
- `run`、参数传递、退出码传递
- 从子目录定位项目
- 头文件依赖触发的增量编译
- 多源文件、嵌套源码目录
- release 构建、clean
- 编译失败、重复目录、非法项目名等错误路径
- 生成 Makefile 的可用性

Windows 版本还使用 Wine + 真实的 w64devkit GCC 验证了 C/C++ 构建运行、
增量头文件依赖、release 构建、退出码、编译错误以及带中文和空格的路径。
macOS 版本用 Zig 交叉编译为 Intel + Apple Silicon 通用二进制，并用
`llvm-lipo`/`llvm-objdump` 校验了 Mach-O 和最低系统版本。

源码结构：

```text
src/
├── main.c        CLI 分发
├── new.c         项目生成
├── build.c       源文件发现、增量编译、链接
├── manifest.c    mmcw.toml 查找与解析
├── proc.c        fork/execvp 或 CreateProcessW 进程封装
├── platform.c    POSIX/Windows 路径、目录、时间、UTF-8 适配
├── util.c        路径、文件、字符串工具
└── version.h

packaging/
├── PKGBUILD                 Arch 包变量、构建、检查和安装规则
├── .SRCINFO                 PKGBUILD 的机器可读元数据
├── build-package.sh         Arch pacman 包
├── build-windows.sh         Windows ZIP
├── build-macos.sh           macOS Universal tar.gz
├── build-linux-portable.sh  Linux tar.gz
├── build-all.sh             全部平台
├── checksums.sh             统一生成 SHA256SUMS
├── common.sh                共享版本变量
├── windows/                 PowerShell/CMD 安装脚本
├── macos/                   ad-hoc 签名安装脚本
└── linux/                   Linux 安装脚本

dist/
├── mmcw-0.1.0-1-x86_64.pkg.tar.zst
├── mmcw-0.1.0-windows-x86_64.zip
├── mmcw-0.1.0-macos-universal.tar.gz
├── mmcw-0.1.0-linux-x86_64.tar.gz
└── SHA256SUMS
```
