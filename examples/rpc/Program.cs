using Indigo.Sdk;

using var rpc = new RpcInvoker(new Uri(args[0]),
    Environment.GetEnvironmentVariable("INDIGO_RPC_TOKEN") ?? throw new Exception("Missing RPC token"));
var users = new Indigo.Generated.Users.Client(rpc);

async Task CheckCount(string stage, int expected)
{
    var actual = await users.CountUsersAsync();
    Console.WriteLine($"{stage}: {actual}");
    if (actual != expected)
        throw new InvalidOperationException($"Expected {expected} users, received {actual}");
}

await CheckCount("Initial users", 0);
await users.AddUserAsync("Alice", 22);
await CheckCount("After adding Alice", 1);
await users.DiscardUserAsync();
await CheckCount("After rolled-back insert", 1);
