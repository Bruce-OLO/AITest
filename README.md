# C++ Hello World (AITest)

最小 C++17 控制台程序：向标准输出打印 `Hello, World!` 并换行，标准错误为空，退出码为 `0`。

## 依赖

- Linux 环境
- `g++`（支持 C++17；已验证 `g++ 12.2.0`）
- GNU `make`（已验证 `4.3`）
- 无第三方依赖

## 构建

```sh
make
```

构建成功后生成可执行文件 `./hello`。

## 运行

```sh
make run
```

或者直接运行已构建的程序：

```sh
./hello
```

预期输出（stdout 恰好 14 字节：`Hello, World!` 加一个 LF 换行符）：

```text
Hello, World!
```

程序行为契约：

- stdout：固定 `Hello, World!\n`（14 字节）
- stderr：空
- 退出码：`0`
- 不读取命令行参数、环境变量或标准输入

## 测试

```sh
make test
```

测试会重新构建 `./hello`，并自动校验：

- stdout 与 `Hello, World!\n` 字节级一致（使用 `cmp -s`，包含末尾换行）；
- stderr 为空；
- 退出码为 `0`。

全部通过时输出 `PASS` 并返回 `0`，任一失败时输出 `FAIL` 并返回非零状态。

## 清理

```sh
make clean
```

删除可执行文件与测试/构建临时产物，可重复执行。

## 文件说明

| 文件 | 说明 |
| --- | --- |
| `main.cpp` | 程序源码，仅使用 C++ 标准库 |
| `Makefile` | 构建、运行、测试与清理目标 |
| `README.md` | 使用说明 |
| `.gitignore` | 忽略构建产物与测试临时文件 |
