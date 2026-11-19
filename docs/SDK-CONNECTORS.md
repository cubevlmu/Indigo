# Indigo RPC Connector

业务应用调用独立运行的 indigod。IndigoBind 为 C#、Java、Go 生成强类型代理。Java 和 Go Connector 也可按契约直接发送 RPC 请求。[服务指南](SERVICE-RPC.md) · [C# 指南](SDK-CSHARP.md)

## 导出契约

```powershell
./build/bin/IndigoBind.exe --input build/accounts.indi --output build/accounts.contract.json --format contract-json
```

JSON 以公开函数标识排序。每项包含 `function`、`module` 和可直接放入请求的 `contract`。`contractVersion` 表示编译制品的契约版本，`contract.version` 表示业务模块版本。数组和具名记录签名携带 `schema: 2`。

## Java

用 Java 17 或更新版构建 `sdk/java`。该项目的 Maven 配置声明 Gson 依赖。可用 `mvn -f sdk/java/pom.xml install` 在本机安装 Connector。

```powershell
./build/bin/IndigoBind.exe --input build/accounts.indi --output build/IndigoBindings.java --format java
```

将 `IndigoBindings.java` 加入应用源码。生成类使用 `indigo.generated` 包，数组映射为 `List<T>`，具名记录映射为 Java record。

```java
var rpc = new indigo.RpcClient(java.net.URI.create("http://127.0.0.1:8787/rpc"), token);
var accounts = new indigo.generated.IndigoBindings.AccountsClient(rpc);
var rows = accounts.ListAccounts();
```

直接发起 JSON-RPC 时可以传入导出的 `contract`。标量接口可沿用省略契约的调用方式。

```java
var rpc = new indigo.RpcClient(java.net.URI.create("http://127.0.0.1:8787/rpc"), token);
var args = new com.google.gson.JsonArray();
args.add(1);
args.add("Ada");
rpc.invoke("Accounts.Add", args, null, 5000);
```

用 `RpcClient.int64`、`uint64` 和 `bytes` 构造无损参数。Decimal、Date、Time、DateTime 用 JSON 字符串传递。服务错误抛出 `RpcError`，HTTP 状态错误抛出 `HttpError`。中断调用线程可以停止等待并取消其 HTTP 请求。

## Go

Go 模块在 `sdk/go`。从本地检出使用时，可在应用的 Go module 中配置 `replace indigo/sdk/go => <检出目录>/sdk/go`。

```powershell
./build/bin/IndigoBind.exe --input build/accounts.indi --output build/bindings.go --format go
```

将生成文件加入应用的 `bindings` 包。数组映射为 slice，记录映射为 struct，可空值用指针表示。嵌套模块名与记录全名中的点和下划线分别转义为 `_d` 与 `_u`。

```go
rpc, err := indigo.NewClient("http://127.0.0.1:8787/rpc", token)
if err != nil {
    return err
}
rows, err := bindings.NewAccountsClient(rpc).ListAccounts(ctx)
```

使用底层 `Invoke` 时，结果是 `json.RawMessage`，可按返回签名解码。用 `indigo.Int64` 和 `indigo.Uint64` 传递宽位整数，用非 nil 的 `[]byte` 传递 Bytes。调用期限或取消通过 `context.Context` 传递。

## 集成验收

在启用 `INDIGO_BUILD_TESTS` 和 `INDIGO_BUILD_RPC` 的构建中，按需启用 `INDIGO_BUILD_GO_TESTS` 或 `INDIGO_BUILD_JAVA_TESTS`。Java 测试还需通过 `INDIGO_GSON_JAR` 指定 Maven 配置中相同版本的 JAR。

```powershell
ctest --test-dir build --output-on-failure -R '^Service\.(CSharpRpc|GoRpc|JavaRpc|JsonRpc)$'
```

Go、Java 与原始 RPC 测试共用 [Contract v1 测试向量](../tests/service/rpc/contract-v1-vectors.json)。
