# indigod：本机 HTTP + JSON-RPC

## 构建与启动

在已配置的 Indigo 构建树中执行：

```powershell
cmake -S . -B build -DINDIGO_BUILD_RPC=ON
cmake --build build --target indigod
```

RPC 默认关闭。启用后，vcpkg 根据项目的清单安装 cpp-httplib、nlohmann/json 和 yaml-cpp。RPC 集成测试另需 Python 3。请用受信任的方式在宿主环境设置 `INDIGO_RPC_TOKEN`（建议生成至少 32 字节随机数，再以不带 padding 的 URL-safe Base64 编码），不要写入源码或启动参数。

```powershell
./build/bin/idcompiler.exe compile tests/service/fixtures/accounts.ind -o build/accounts.indi
./build/bin/indigod.exe --module build/accounts.indi --port 8787 --db Main=:memory: --apply-schema --allow Accounts.Add --allow Accounts.ReadTotal --allow Accounts.ListAccounts
```

`--db` 和 `--allow` 可重复；每个逻辑数据库必须配置，至少允许一个公开函数。`--apply-schema` 为所有配置的逻辑数据库应用 schema，默认不应用。`--port 0` 分配本机可用端口，启动成功会输出 `READY <port>`。

也可以将启动选项保存为 `indigod.yaml`：

```yaml
module: build/accounts.indi
port: 8787
console: true
stdlib: false
token_env: INDIGO_RPC_TOKEN
allow:
  - Accounts.Add
  - Accounts.ReadTotal
databases:
  Main:
    driver: sqlite
    path: ":memory:"
    apply_schema: true
limits:
  request_bytes: 65536
  response_bytes: 1048576
  arguments: 64
  workers: 4
  queue: 16
  io_timeout_seconds: 5
  default_timeout_ms: 5000
  max_timeout_ms: 30000
```

运行 `indigod --config indigod.yaml`。模块路径和 SQLite 文件路径相对于配置文件所在目录解析。MySQL 和 PostgreSQL 使用 `driver: mysql` 或 `driver: postgresql`，同时用 `env` 指定连接配置所在的环境变量。若同时使用命令行参数，把 `--config` 放在第一位。后续 `--module` 和 `--port` 覆盖 YAML 的值，`--allow` 和数据库参数补充 YAML 中的条目。

将 `console` 设为 `true` 或传入 `--console` 后，可在标准输入逐行执行 `help` 查看命令、`status` 查看监听端口、`stop` 正常关闭服务。

## 请求格式

模块使用 Indigo 标准库时，在服务启动时加上 `--stdlib`，允许它绑定模块已声明的标准库函数。

`POST /rpc`，`Content-Type: application/json`，`Authorization: Bearer <token>`。仅支持一条带 ID 的 JSON-RPC 2.0 请求，不支持批量、通知、模块装载和任意 SQL。

```json
{"jsonrpc":"2.0","id":"request-1","method":"indigo.invoke","params":{"function":"Accounts.Add","args":[1,"Ada"]}}
```

生成的代理带 `params.contract`，格式为 `{"version":[major,minor,patch],"parameters":[["name",type],...],"result":type}`。标量类型为 `[scalar,nullable]`，编号 0–14 依次为 Unit、Bool、Char、Int32、Int64、UInt32、UInt64、Float32、Float64、Decimal、String、Bytes、Date、Time、DateTime。标量调用仍可省略契约。

使用数组或记录的签名要求 `params.contract.schema` 为 2。数组描述为 `[15,nullable,elementType]`，记录描述为 `[16,nullable,"Module.Record",[["field",type],...]]`，字段按声明顺序排列。记录字段支持标量及可空标量。数组可嵌套，数组与记录合计最多四层。服务在授权之后、执行之前检查契约，缺少必需契约或契约不匹配返回 `-32004`。

数组值用 JSON 数组，记录值用 JSON 对象。记录的每个字段都要出现，可空字段用显式 `null`。缺字段、多字段、非空值类型不匹配返回 `-32602`。

成功时返回 `{"jsonrpc":"2.0","id":"request-1","result":null}`。ID 可以是长度不超过 256 字节的字符串或 JSON 安全范围内的整数。参数按签名排序；缺省不是 null。Bool、32 位整数、Unicode scalar（Char）、有限浮点和字符串使用对应 JSON 值；Int64/UInt64 使用规范十进制字符串；Bytes 使用带标准 padding 的 Base64；Decimal 与日期时间沿用 Runtime 文本，不做时区转换或精度近似。Nullable 使用 JSON null；Unit 结果同样为 null。

非法 JSON、请求、方法和参数分别返回 `-32700`、`-32600`、`-32601` 和 `-32602`。没有授权的公开标识与未知标识均返回 `-32601`。业务执行失败返回 `-32000`，不公开 SQL 或底层异常。错误 token 返回 HTTP 401，内容类型错误返回 415，消息体超限由 HTTP 层拒绝（413）。

## 就绪与停止

`GET /readyz` 返回 HTTP 204，表示服务已加载模块并可以接收请求。该端点在本机供进程管理器探测。可以用 `python scripts/run-service.py <indigod 可执行文件> <原有启动参数>` 前台启动并检查就绪。Windows 前台用 Ctrl+C 停止，Unix 进程管理器可发送 SIGTERM。服务停止接收新连接，等待正在处理的请求结束。

## 部署与调用限制

indigod 监听 IPv4 环回地址 `127.0.0.1`。跨主机部署由同机 HTTPS 反向代理处理 TLS，将 `POST /rpc` 转发到环回地址，保留 Content-Type 与 Authorization 头。C# Connector 接受证书可由系统验证的 HTTPS 地址，业务函数继续由 indigod 校验 Bearer token 和白名单。

默认请求体上限 64 KiB，最多 64 个参数。编码后的成功响应上限为 1 MiB，超出时返回 `-32005`。HTTP 有四个工作线程和有界排队，读写各设五秒空闲超时。服务启动后导出列表固定，业务调用串行进入同一个 Runtime。`params.timeoutMs` 可选，必须为不超过 `max_timeout_ms` 的正整数，缺省使用 `default_timeout_ms`。从 HTTP handler 接收已读取的请求开始计时，包含解析与 Service 排队。`-32002` 表示观察到取消，`-32003` 表示执行期限到期。取消在安全点生效。超时、断线或结果超限时，写入可能已经提交。

线协议兼容性样例见 [Contract v1 测试向量](../tests/service/rpc/contract-v1-vectors.json)。

验证：`ctest --test-dir build --output-on-failure -R '^Service\.'`。
