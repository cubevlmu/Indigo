# MySQL 与 PostgreSQL 后端

默认构建使用 SQLite。启用下列选项时，vcpkg 会额外安装对应的客户端库。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
    -DINDIGO_ENABLE_MYSQL=ON -DINDIGO_ENABLE_POSTGRESQL=ON
cmake --build build --parallel 4
```

Windows 使用动态 triplet 时，部署程序时请一并复制构建生成的依赖 DLL。运行时按宿主绑定为同一个 `.indi` 模块选择 SQL 方言。

## 配置宿主

- **MySQL Connector/C**：连接设置是 MySQL 客户端选项文件路径，使用 `[indigo]`（亦遵循客户端的 `[client]` 选项处理），例如 `host`、`port`、`database`、`user`，认证和 TLS 按客户端设置。预先创建目标数据库，保护私有配置文件。
- **PostgreSQL (libpq)**：连接设置是 libpq conninfo 或连接 URI；可用 `service=...`、passfile 和 `sslmode=verify-full` 等 libpq 配置。预先创建目标数据库。直接声明在 Indigo database 下的表遵循连接的 `search_path`；显式 Indigo schema 会生成相应限定名。
- **CLI / indigod**：在现有参数上使用 `--mysql Main=INDIGO_APP_MYSQL` 或 `--postgresql Main=INDIGO_APP_PG`，右侧是由宿主设置的**环境变量名**，不是连接秘密。SQLite 保留 `--db Main=<path>`。仅在需要创建 schema 时使用 Runner 的 `--schema` 或 `indigod` 的 `--apply-schema`。
- **原生 Runtime**：通过 `Runtime::bindDatabase` 绑定驱动连接。RPC 的数据库配置在 `indigod` 启动时加载。参见 [Runtime 集成](RUNTIME-INTEGRATION.md)。

## 行为差异

两种远程驱动都使用原生参数绑定。验收覆盖 CRUD、NULL、Binary、事务与保存点。PostgreSQL 文本不允许嵌入 NUL，请使用 `bytes` 存储任意字节。MySQL DDL 可能隐式提交，自动建表不做 schema 迁移；MySQL 的 TEXT/BLOB 索引限制仍适用。自动建表拒绝跨表循环外键，PostgreSQL 不支持 `uint64` identity。数据库操作的 NULL、排序、类型和精度遵循各数据库语义，不承诺所有 SQL 表达式跨方言完全等价。

当前远程驱动采用同步客户端调用：在 SQL 边界遵循 VM 执行控制，不承诺在语句或网络 I/O 阻塞中立即取消。应配置数据库客户端、服务端的连接/锁/语句超时。取消或断线不能撤回已提交的结果。

## 集成测试

仅在专用空测试库运行（测试会创建表并写数据）。`INDIGO_TEST_MYSQL` 为选项文件路径，`INDIGO_TEST_POSTGRESQL` 为 conninfo。未配置的远程实例会标为跳过，不能作为通过。

```powershell
ctest --test-dir build --output-on-failure -R '^Runtime\.Database\.'
```
