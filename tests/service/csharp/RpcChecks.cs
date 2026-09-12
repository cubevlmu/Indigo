using Indigo.Sdk;
using System.Diagnostics;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

internal static class RpcChecks
{
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new Exception(message);
    }

    private static async Task ExpectRpc(IndigoRpcFailure failure, Func<Task> operation)
    {
        try { await operation(); throw new Exception($"Expected {failure}"); }
        catch (IndigoRpcException e) when (e.Failure == failure) { }
    }

    private static async Task ExpectIndigo(IndigoErrorCode code, Func<Task> operation)
    {
        try { await operation(); throw new Exception($"Expected {code}"); }
        catch (IndigoException e) when (e.Code == code) { }
    }

    private static async Task<(string Inserted, string Updated, int AfterFailure, int AfterDelete)> Business(IIndigoInvoker invoker)
    {
        var accounts = new Indigo.Generated.Accounts.Client(invoker);
        Check(await accounts.ReadTotalAsync() == 0, "scenario database is not fresh");
        await accounts.AddAsync(1, "Ada\0中🚀");
        var inserted = await accounts.ReadNameAsync(1);
        await accounts.RenameAsync(1, "O'Reilly");
        var updated = await accounts.ReadNameAsync(1);
        await ExpectIndigo(IndigoErrorCode.ExecutionFailed, () => accounts.AddThenFailAsync(2, 1).AsTask());
        var afterFailure = await accounts.ReadTotalAsync();
        Check(await accounts.ReadNameAsync(1) == updated, "failed write changed existing row");
        await accounts.RemoveAsync(1);
        return (inserted, updated, afterFailure, await accounts.ReadTotalAsync());
    }

    public static async Task Run(string artifact, string executable)
    {
        var token = Convert.ToHexString(RandomNumberGenerator.GetBytes(32));
        var start = new ProcessStartInfo(executable) { UseShellExecute = false, RedirectStandardOutput = true };
        start.Environment["INDIGO_RPC_TOKEN"] = token;
        foreach (string arg in new[] {"--module", artifact, "--port", "0", "--db", "Main=:memory:", "--apply-schema"})
            start.ArgumentList.Add(arg);
        foreach (string function in new[] {"Accounts.Add", "Accounts.ReadName", "Accounts.ReadTotal", "Accounts.Rename",
                     "Accounts.Remove", "Accounts.AddThenFail", "Accounts.Echo", "Wire.EchoBytes", "Wire.EchoSigned",
                     "Wire.EchoUnsigned", "Wire.Expand", "Wire.EchoOptionalIds",
                     "Accounts.ListAccounts", "Accounts.EchoRows", "Accounts.SetNickname"})
        {
            start.ArgumentList.Add("--allow");
            start.ArgumentList.Add(function);
        }
        Uri endpoint;
        using (var server = Process.Start(start) ?? throw new Exception("Could not start IndigoServe"))
        {
            try
            {
                var ready = await server.StandardOutput.ReadLineAsync().WaitAsync(TimeSpan.FromSeconds(10));
                if (ready is null || !ready.StartsWith("READY ", StringComparison.Ordinal) || !int.TryParse(ready.AsSpan(6), out int port))
                    throw new Exception("IndigoServe did not announce its port");
                endpoint = new Uri($"http://127.0.0.1:{port}/rpc");
                using var rpc = new RpcInvoker(endpoint, token);
                var actual = await Business(rpc);
                Check(actual == ("Ada\0中🚀", "O'Reilly", 1, 0), "unexpected RPC CRUD or rollback result");
                var wire = new Indigo.Generated.Wire.Client(rpc);
                var accounts = new Indigo.Generated.Accounts.Client(rpc);
                await RecordChecks(accounts);
                Check(await wire.EchoOptionalIdsAsync(null) is null &&
                      (await wire.EchoOptionalIdsAsync([]))?.Count == 0 &&
                      (await wire.EchoOptionalIdsAsync([7]))?.Single() == 7, "null and empty arrays were conflated");
                Check(await accounts.EchoAsync(null) is null && await accounts.EchoAsync("hello") == "hello", "nullable mismatch");
                Check(await wire.EchoSignedAsync(long.MinValue) == long.MinValue &&
                      await wire.EchoUnsignedAsync(ulong.MaxValue) == ulong.MaxValue, "integer precision lost");
                byte[] bytes = [0, 255, 17, 19];
                Check((await wire.EchoBytesAsync(bytes)).Span.SequenceEqual(bytes), "base64 mismatch");
                await ExpectRpc(IndigoRpcFailure.ResponseTooLarge,
                    () => wire.ExpandAsync(new string('x', 32 * 1024)).AsTask());
                await ExpectIndigo(IndigoErrorCode.InvalidArgument,
                    () => accounts.AddAsync(2, new string('x', 64 * 1024)).AsTask());
                using var unauthorized = new RpcInvoker(endpoint, new string('x', 32));
                await ExpectRpc(IndigoRpcFailure.Unauthorized,
                    () => new Indigo.Generated.Accounts.Client(unauthorized).AddAsync(2, "unauthorized").AsTask());
                await ExpectIndigo(IndigoErrorCode.NotFound, () => new Indigo.Generated.Other.Client(rpc).ReadTotalAsync().AsTask());
                var stale = new IndigoFunction("Accounts.Add", "Accounts", new(2, 0, 0),
                    new(IndigoScalar.Unit, false), [new("id", new(IndigoScalar.Int32, false)), new("name", new(IndigoScalar.String, false))]);
                await ExpectIndigo(IndigoErrorCode.ContractMismatch, () => rpc.InvokeAsync(stale,
                    new IndigoValue[] { IndigoValue.From(2), IndigoValue.From("stale") }).AsTask());
                using var stop = new CancellationTokenSource();
                stop.Cancel();
                try { await accounts.AddAsync(2, "pre-cancelled", stop.Token); throw new Exception("expected cancellation"); }
                catch (OperationCanceledException e) when (e.CancellationToken == stop.Token) { }
                Check(await accounts.ReadTotalAsync() == 0, "failed calls wrote rows");
            }
            finally
            {
                if (!server.HasExited) server.Kill();
                await server.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(5));
            }
        }
        using var down = new RpcInvoker(endpoint, token, transportTimeout: TimeSpan.FromSeconds(10));
        await ExpectRpc(IndigoRpcFailure.Transport, () => new Indigo.Generated.Accounts.Client(down).ReadTotalAsync().AsTask());
        await ProtocolTests(token);
    }

    private static async Task RecordChecks(Indigo.Generated.Accounts.Client accounts)
    {
        Check((await accounts.ListAccountsAsync()).Count == 0, "expected an empty list");
        await accounts.AddAsync(8, "Lin");
        await accounts.AddAsync(3, "Ada");
        await accounts.SetNicknameAsync(8, "中🚀");
        var rows = await accounts.ListAccountsAsync();
        Check(rows.Count == 2 && rows[0].id == 3 && rows[0].name == "Ada" && rows[0].nickname is null &&
              rows[1].id == 8 && rows[1].name == "Lin" && rows[1].nickname == "中🚀", "record fields or ordering changed");
        var echoed = await accounts.EchoRowsAsync([null, rows[1]]);
        Check(echoed.Count == 2 && echoed[0] is null && echoed[1]?.nickname == "中🚀", "nullable record did not round-trip");
        await accounts.RemoveAsync(3);
        await accounts.RemoveAsync(8);
    }

    private static async Task ProtocolTests(string token)
    {
        using var listener = new TcpListener(IPAddress.Loopback, 0);
        listener.Start();
        using var guard = new CancellationTokenSource(TimeSpan.FromSeconds(5));
        var endpoint = new Uri($"http://127.0.0.1:{((IPEndPoint)listener.LocalEndpoint).Port}/rpc");
        using var rpc = new RpcInvoker(endpoint, token, transportTimeout: TimeSpan.FromSeconds(2));
        var accounts = new Indigo.Generated.Accounts.Client(rpc);
        var wrongId = Respond(listener, _ => JsonResponse("""{"jsonrpc":"2.0","id":"wrong-id","result":1}"""), guard.Token);
        await ExpectRpc(IndigoRpcFailure.Protocol, () => accounts.ReadTotalAsync().AsTask());
        await wrongId;

        var deadline = Respond(listener, id => JsonResponse($$$"""{"jsonrpc":"2.0","id":"{{{id}}}","error":{"code":-32003,"message":"Deadline exceeded"}}"""), guard.Token);
        try { await accounts.ReadTotalAsync(); throw new Exception("expected server deadline"); }
        catch (IndigoDeadlineExceededException) { }
        await deadline;

        var oversized = Respond(listener, _ => "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 1048577\r\nConnection: close\r\n\r\n", guard.Token);
        await ExpectRpc(IndigoRpcFailure.ResponseTooLarge, () => accounts.ReadTotalAsync().AsTask());
        await oversized;

        var dropped = Respond(listener, _ => null, guard.Token);
        await ExpectRpc(IndigoRpcFailure.Transport, () => accounts.AddAsync(1, "connection dropped").AsTask());
        await dropped;
        Check(!listener.Pending(), "connector retried a write after the server received it");

        using (var stop = new CancellationTokenSource())
        {
            var pending = accounts.AddAsync(2, "cancelled", stop.Token).AsTask();
            using var waiting = await listener.AcceptTcpClientAsync(guard.Token);
            stop.Cancel();
            try { await pending; throw new Exception("expected caller cancellation"); }
            catch (OperationCanceledException e) when (e.CancellationToken == stop.Token) { }
        }

        using var shortWait = new RpcInvoker(endpoint, token, transportTimeout: TimeSpan.FromMilliseconds(100));
        var accept = listener.AcceptTcpClientAsync(guard.Token).AsTask();
        await ExpectRpc(IndigoRpcFailure.TransportTimeout,
            () => new Indigo.Generated.Accounts.Client(shortWait).ReadTotalAsync().AsTask());
        using var unresponsive = await accept;
    }

    private static string JsonResponse(string body) =>
        $"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {body.Length}\r\nConnection: close\r\n\r\n{body}";

    private static async Task Respond(TcpListener listener, Func<string, string?> response, CancellationToken token)
    {
        using var connection = await listener.AcceptTcpClientAsync(token);
        using var stream = connection.GetStream();
        using var reader = new StreamReader(stream, Encoding.ASCII, leaveOpen: true);
        int length = 0;
        while (true)
        {
            var line = await reader.ReadLineAsync(token);
            if (string.IsNullOrEmpty(line)) break;
            if (line.StartsWith("Content-Length:", StringComparison.OrdinalIgnoreCase))
                length = int.Parse(line.AsSpan("Content-Length:".Length));
        }
        var input = new char[length];
        Check(await reader.ReadBlockAsync(input.AsMemory(), token) == length && length > 0, "incomplete RPC request");
        using var json = JsonDocument.Parse(input.AsMemory());
        var reply = response(json.RootElement.GetProperty("id").GetString()!);
        if (reply is not null) await stream.WriteAsync(Encoding.ASCII.GetBytes(reply), token);
    }
}
