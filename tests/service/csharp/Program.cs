using Indigo.Sdk;
using System.Text;

static void Check(bool condition, string message)
{
    if (!condition) throw new Exception(message);
}

if (args.Length == 2)
{
    await RpcChecks.Run(args[0], args[1]);
    return;
}
if (args.Length != 0) throw new ArgumentException("Expected no arguments or an artifact and server executable");

var invoker = new FakeInvoker();
var accounts = new Indigo.Generated.Accounts.Client(invoker);
var other = new Indigo.Generated.Other.Client(invoker);
var wire = new Indigo.Generated.Wire.Client(invoker);
var binding = new Indigo.Generated.Binding.@class.Client(invoker);
using var source = new CancellationTokenSource();
await accounts.AddAsync(9, "Ada", source.Token);
Check(invoker.Last!.Id == "Accounts.Add" && invoker.Last.Module == "Accounts" &&
      invoker.Last.Version == new IndigoVersion(1, 0, 0) &&
      invoker.Last.Parameters[0] == new IndigoParameter("id", new(IndigoScalar.Int32, false)) &&
      invoker.Last.Parameters[1].Name == "name" && invoker.Last.Result.Scalar == IndigoScalar.Unit &&
      invoker.Token == source.Token, "wrong dispatch metadata or token");
Check(invoker.Arguments[0].Get<int>() == 9 && invoker.Arguments[1].Get<string>() == "Ada", "arguments were reordered");
Check(await accounts.ReadTotalAsync() == 1 && await other.ReadTotalAsync() == 42, "short name collision");
Check(await accounts.EchoAsync(null) is null && await accounts.EchoAsync("abc") == "abc", "nullable text mismatch");
Check(await binding.NullableNumberAsync(@class: null, cancellationToken: false, cancellationToken_: source.Token) is null &&
      await binding.NullableNumberAsync(13, false) == 13, "nullable value mismatch");
Check(await wire.EchoSignedAsync(long.MinValue) == long.MinValue, "Int64 changed");
Check(await wire.EchoUnsignedAsync(ulong.MaxValue) == ulong.MaxValue, "UInt64 changed");
byte[] blob = [0, 255, 1];
Check((await wire.EchoBytesAsync(blob)).Span.SequenceEqual(blob), "bytes changed");
var amount = new IndigoDecimal("123456789012345678901234567890.01");
Check(await binding.ScalarsAsync(true, new Rune(0x1f680), int.MinValue, uint.MaxValue, 1.5f, 2.25,
    amount, new IndigoDate("2026-11-23"), new IndigoTime("12:30:01"),
    new IndigoDateTime("2026-11-23T12:30:01+05:00")) == amount, "decimal text changed");
Check(invoker.Arguments[1].Get<Rune>().Value == 0x1f680 && invoker.Arguments[3].Get<uint>() == uint.MaxValue &&
      invoker.Arguments[4].Get<float>() == 1.5f && invoker.Arguments[5].Get<double>() == 2.25 &&
      invoker.Arguments[7].Get<IndigoDate>().Text == "2026-11-23" &&
      invoker.Arguments[8].Get<IndigoTime>().Text == "12:30:01" &&
      invoker.Arguments[9].Get<IndigoDateTime>().Text.EndsWith("+05:00", StringComparison.Ordinal), "scalar type changed");

var failure = new InvalidOperationException("business failure");
invoker.Failure = failure;
try { await accounts.ReadTotalAsync(); throw new Exception("expected invoker error"); }
catch (InvalidOperationException e) when (ReferenceEquals(e, failure)) { }
invoker.Failure = null;
source.Cancel();
try { await accounts.ReadTotalAsync(source.Token); throw new Exception("expected cancellation"); }
catch (OperationCanceledException e) when (e.CancellationToken == source.Token) { }

sealed class FakeInvoker : IIndigoInvoker
{
    public IndigoFunction? Last { get; private set; }
    public IndigoValue[] Arguments { get; private set; } = [];
    public CancellationToken Token { get; private set; }
    public Exception? Failure { get; set; }

    public ValueTask<IndigoValue> InvokeAsync(IndigoFunction function, ReadOnlyMemory<IndigoValue> arguments,
        CancellationToken cancellationToken = default)
    {
        Last = function;
        Arguments = arguments.ToArray();
        Token = cancellationToken;
        if (cancellationToken.IsCancellationRequested) return ValueTask.FromCanceled<IndigoValue>(cancellationToken);
        if (Failure is not null) return ValueTask.FromException<IndigoValue>(Failure);
        return ValueTask.FromResult(function.Id switch
        {
            "Accounts.Add" => default,
            "Accounts.ReadTotal" => IndigoValue.From(1),
            "Other.ReadTotal" => IndigoValue.From(42),
            "Binding.class.Scalars" => Arguments[6],
            _ => Arguments[0]
        });
    }
}
