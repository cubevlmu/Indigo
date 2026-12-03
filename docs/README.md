# Indigo 文档

[V0.1.0 使用说明书](registration/使用说明书.pdf)

## 使用 Indigo

- [启动 indigod 并发起 RPC 请求](SERVICE-RPC.md)
- [生成 C# 代理并连接 indigod](SDK-CSHARP.md)
- [使用 Java、Go Connector 或导出契约 JSON](SDK-CONNECTORS.md)
- [配置 SQLite、MySQL 和 PostgreSQL](DATABASE-BACKENDS.md)
- [在原生程序中使用 Runtime](RUNTIME-INTEGRATION.md)
- [运行示例](../examples/README.md)和[使用标准库](../modules/standardlib/ind/README.md)

## 开发 Indigo

- [实现状态和功能边界](STATUS.md)
- [构建验收命令与平台矩阵](TESTING.md)
- [RPC 路线图](../tasks/plan.md)和[当前任务](../tasks/todo.md)
- [运行时架构](RUNTIME-ARCHITECTURE.md)
- [IR 规范](ir-spec-v0.1.md)和 [IR 与运行时契约](ir-runtime-contract-v0.1.md)
- [INDI 二进制格式](indi-binary-format-v1.md)和[模块加载](indi-binary-runtime-loading.md)

[历史资料](archive/README.md)按编译器、运行时、早期设计和项目计划归档。

## 仓库历史

项目统一在 `main` 分支维护。2026 年 12 月 3 日整理源码时，将同一份项目快照分组提交，并合入一条按日模拟的历史。模拟提交覆盖 2026 年 3 月 1 日至 12 月 3 日，其正文标有 `Simulated daily timeline`。这些日期用于展示文件分组顺序。使用 `git log --first-parent main` 可查看主线整理和后续维护记录。
