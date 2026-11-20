# C# Binding 与 SDK

C# 应用使用 `RpcInvoker` 连接独立运行的 [indigod](SERVICE-RPC.md)。

`IndigoBind` 是离线生成工具。它读取并验证 `.indi`，只为 `@export` 函数生成 C#；不会加载 Runtime、执行 `init`、连接数据库或发起网络请求。

```powershell
cmake --build build --target IndigoBind
./build/bin/idcompiler.exe compile tests/service/fixtures/accounts.ind -o build/accounts.indi
./build/bin/IndigoBind.exe --input build/accounts.indi --output build/Accounts.g.cs
```

把生成的 `.g.cs` 加入 .NET 8 项目，并引用 `sdk/csharp/Indigo.Sdk.csproj`。为每个公开逻辑模块生成一个 `Indigo.Generated.<模块名>.Client`，例如：

```csharp
static async Task<int> AddAccountAsync(Indigo.Sdk.IIndigoInvoker invoker, CancellationToken cancellationToken)
{
    var accounts = new Indigo.Generated.Accounts.Client(invoker);
    await accounts.AddAsync(1, "Ada", cancellationToken);
    return await accounts.ReadTotalAsync(cancellationToken);
}
```

`IIndigoInvoker` 收到稳定公开标识、模块版本、参数和结果类型、业务值及原样传递的取消令牌。应用将 `RpcInvoker` 传给生成的客户端。

- Unit 映射到 `ValueTask`；其他类型映射到 `ValueTask<T>`，可空标量使用 `T?`。
- 整数保留符号和位宽，字符用 `Rune`，Bytes 用 `ReadOnlyMemory<byte>`；调用结束前不要修改该内存的底层数组。
- Decimal、Date、Time、DateTime 分别使用保留原始文本的独立类型，不强制转换精度或时区。
- 公开数组生成 `IReadOnlyList<T>`，具名投影生成有只读属性的 DTO。数组本身、数组元素及记录字段的可空性分别映射到 `?`。
- 旧制品无导出、损坏制品或 C# 命名冲突会给出诊断。标量制品沿用 Contract v1。

## 应用集成

将模块及数据库配置移到 indigod 的启动配置。在应用中改用 RpcInvoker，继续使用原有生成代理。需要进程内集成的原生宿主使用 [Runtime](RUNTIME-INTEGRATION.md)。

## RPC

启动 [indigod](SERVICE-RPC.md) 并允许业务所需的公开函数后，用同一份代理代码：

```csharp
using var invoker = new Indigo.Sdk.RpcInvoker(
    new Uri("http://127.0.0.1:8787/rpc"),
    Environment.GetEnvironmentVariable("INDIGO_RPC_TOKEN")!,
    timeoutMs: 5_000,
    transportTimeout: TimeSpan.FromSeconds(10));
int count = await AddAccountAsync(invoker, cancellationToken);
```

Connector 支持 `http://127.0.0.1:<port>/rpc` 或证书可由系统验证的 HTTPS `/rpc` 地址。SDK 发送签名供服务端在执行前校验。服务端期限映射到 `IndigoDeadlineExceededException`，传输、鉴权、HTTP 状态、协议格式和响应超限通过 `IndigoRpcException.Failure` 区分。调用方取消会停止等待 HTTP。超时或断线后写入可能已提交，SDK 不自动重试写操作。

按照[项目说明](../README.md)配置 vcpkg 后，可在同一构建目录启用 .NET 集成测试。测试需要 .NET 8 SDK 或可构建 .NET 8 的较新 SDK。

```powershell
cmake -S . -B build -DINDIGO_BUILD_TESTS=ON -DINDIGO_BUILD_RPC=ON -DINDIGO_BUILD_CSHARP_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure -R '^Service\.CSharp(Binding|Rpc)$'
```
