using System.Text;

namespace Indigo.Sdk;

public enum IndigoScalar
{
    Unit = 0, Bool = 1, Char = 2, Int32 = 3, Int64 = 4, UInt32 = 5, UInt64 = 6,
    Float32 = 7, Float64 = 8, Decimal = 9, String = 10, Bytes = 11, Date = 12,
    Time = 13, DateTime = 14, Array = 15, Record = 16
}

public readonly record struct IndigoType(IndigoScalar Scalar, bool Nullable)
{
    public IndigoAggregate? Aggregate { get; private init; }

    public static IndigoType Array(IndigoType element, bool nullable) =>
        new(IndigoScalar.Array, nullable) { Aggregate = new(element, null, []) };

    public static IndigoType Record(string name, IndigoParameter[] fields, bool nullable) =>
        new(IndigoScalar.Record, nullable) { Aggregate = new(null, name, fields) };
}

public sealed class IndigoAggregate
{
    internal IndigoAggregate(IndigoType? element, string? name, IndigoParameter[] fields)
    {
        Element = element;
        Name = name;
        Fields = Array.AsReadOnly((IndigoParameter[])fields.Clone());
    }

    public IndigoType? Element { get; }
    public string? Name { get; }
    public IReadOnlyList<IndigoParameter> Fields { get; }
}
public readonly record struct IndigoParameter(string Name, IndigoType Type);
public readonly record struct IndigoVersion(ushort Major, ushort Minor, ushort Patch);

public sealed class IndigoFunction(string id, string module, IndigoVersion version,
    IndigoType result, IndigoParameter[] parameters)
{
    public string Id { get; } = id;
    public string Module { get; } = module;
    public IndigoVersion Version { get; } = version;
    public IndigoType Result { get; } = result;
    public IReadOnlyList<IndigoParameter> Parameters { get; } = Array.AsReadOnly((IndigoParameter[])parameters.Clone());
}

// Distinct text types preserve the payload without choosing a precision,
// calendar conversion or time zone that Contract v1 does not specify.
public readonly record struct IndigoDecimal(string Text);
public readonly record struct IndigoDate(string Text);
public readonly record struct IndigoTime(string Text);
public readonly record struct IndigoDateTime(string Text);

public readonly struct IndigoValue
{
    private readonly object? value;
    private IndigoValue(object? value) => this.value = value;

    public bool IsNull => value is null;

    public static IndigoValue From<T>(T value) => value switch
    {
        null => default,
        bool or Rune or int or long or uint or ulong or float or double or string or ReadOnlyMemory<byte>
            => new IndigoValue(value),
        IndigoDecimal { Text: not null } or IndigoDate { Text: not null } or
        IndigoTime { Text: not null } or IndigoDateTime { Text: not null } => new IndigoValue(value),
        _ => throw new ArgumentException("Not an Indigo scalar", nameof(value))
    };

    public static IndigoValue FromFields(params IndigoValue[] fields) =>
        new((IndigoValue[])fields.Clone());

    public static IndigoValue FromArray<T>(IReadOnlyList<T>? items, Func<T, IndigoValue> encode)
    {
        if (items is null) return default;
        var encoded = new IndigoValue[items.Count];
        for (int i = 0; i < encoded.Length; ++i) encoded[i] = encode(items[i]);
        return new IndigoValue(encoded);
    }

    public IndigoValue Field(int index) => GetRequired<IndigoValue[]>()[index];

    public IReadOnlyList<T> ReadArray<T>(Func<IndigoValue, T> decode)
    {
        var items = GetRequired<IndigoValue[]>();
        var result = new T[items.Length];
        for (int i = 0; i < items.Length; ++i) result[i] = decode(items[i]);
        return result;
    }

    public T Get<T>()
    {
        if (value is T typed) return typed;
        if (value is null && default(T) is null) return default!;
        throw new InvalidOperationException("Indigo result does not match its declared type");
    }

    public T GetRequired<T>() => value is T typed
        ? typed : throw new InvalidOperationException("Indigo result does not match its declared non-null type");

    public void RequireUnit()
    {
        if (!IsNull) throw new InvalidOperationException("Indigo result must be Unit");
    }
}

public interface IIndigoInvoker
{
    ValueTask<IndigoValue> InvokeAsync(IndigoFunction function, ReadOnlyMemory<IndigoValue> arguments,
        CancellationToken cancellationToken = default);
}
