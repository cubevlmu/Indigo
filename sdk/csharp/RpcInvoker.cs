using System.Globalization;
using System.Net;
using System.Net.Http.Headers;
using System.Text;
using System.Text.Json;

namespace Indigo.Sdk;

public enum IndigoRpcFailure { Transport, TransportTimeout, Unauthorized, HttpStatus, Protocol, ResponseTooLarge }

public sealed class IndigoRpcException(IndigoRpcFailure failure, HttpStatusCode? statusCode = null)
    : Exception($"Indigo RPC failed: {failure}")
{
    public IndigoRpcFailure Failure { get; } = failure;
    public HttpStatusCode? StatusCode { get; } = statusCode;
}

// <summary>Invokes IndigoServe over local HTTP or HTTPS. Cancellation stops the HTTP wait, not necessarily server execution.</summary>
public sealed class RpcInvoker : IIndigoInvoker, IDisposable
{
    private const int RequestLimit = 64 * 1024;
    private const int ResponseLimit = 1024 * 1024;
    private readonly HttpClient client;
    private readonly Uri endpoint;
    private readonly string token;
    private readonly int timeoutMs;
    private readonly TimeSpan transportTimeout;

    public RpcInvoker(Uri endpoint, string token, int timeoutMs = 5000, TimeSpan? transportTimeout = null)
    {
        ArgumentNullException.ThrowIfNull(endpoint);
        ArgumentNullException.ThrowIfNull(token);
        if (!endpoint.IsAbsoluteUri || endpoint.Host.Length == 0 ||
            (endpoint.Scheme != Uri.UriSchemeHttps && !(endpoint.Scheme == Uri.UriSchemeHttp && endpoint.Host == "127.0.0.1")) ||
            endpoint.AbsolutePath != "/rpc" || endpoint.UserInfo.Length != 0 ||
            endpoint.Query.Length != 0 || endpoint.Fragment.Length != 0)
            throw new ArgumentException("Expected an HTTPS /rpc endpoint or http://127.0.0.1:<port>/rpc", nameof(endpoint));
        if (token.Length is < 32 or > 256 || token.Any(c => !(char.IsAsciiLetterOrDigit(c) || c is '-' or '_')))
            throw new ArgumentException("Expected a 32–256 character URL-safe token", nameof(token));
        if (timeoutMs is < 1 or > 30000) throw new ArgumentOutOfRangeException(nameof(timeoutMs));
        this.transportTimeout = transportTimeout ?? TimeSpan.FromSeconds(35);
        if (this.transportTimeout <= TimeSpan.Zero || this.transportTimeout.TotalMilliseconds > int.MaxValue)
            throw new ArgumentOutOfRangeException(nameof(transportTimeout));
        this.endpoint = endpoint;
        this.token = token;
        this.timeoutMs = timeoutMs;
        client = new HttpClient(new SocketsHttpHandler { AllowAutoRedirect = false, UseProxy = false, UseCookies = false })
            { Timeout = Timeout.InfiniteTimeSpan };
    }

    public void Dispose() => client.Dispose();

    public async ValueTask<IndigoValue> InvokeAsync(IndigoFunction function, ReadOnlyMemory<IndigoValue> arguments,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(function);
        cancellationToken.ThrowIfCancellationRequested();
        if (arguments.Length != function.Parameters.Count || arguments.Length > 64)
            throw new IndigoException(IndigoErrorCode.InvalidArgument);
        var id = Guid.NewGuid().ToString("N");
        byte[] body;
        try { body = BuildBody(id, function, arguments.Span, timeoutMs); }
        catch (InvalidOperationException) { throw new IndigoException(IndigoErrorCode.InvalidArgument); }
        using var request = new HttpRequestMessage(HttpMethod.Post, endpoint)
        {
            Content = new ByteArrayContent(body),
            Version = HttpVersion.Version11,
            VersionPolicy = HttpVersionPolicy.RequestVersionExact
        };
        request.Content.Headers.ContentType = new MediaTypeHeaderValue("application/json");
        request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", token);
        request.Headers.ConnectionClose = true;
        using var timer = new CancellationTokenSource(transportTimeout);
        using var linked = CancellationTokenSource.CreateLinkedTokenSource(timer.Token, cancellationToken);
        try
        {
            using var response = await client.SendAsync(request, HttpCompletionOption.ResponseHeadersRead, linked.Token)
                .ConfigureAwait(false);
            if (response.StatusCode is HttpStatusCode.Unauthorized or HttpStatusCode.Forbidden)
                throw new IndigoRpcException(IndigoRpcFailure.Unauthorized, response.StatusCode);
            if (response.StatusCode != HttpStatusCode.OK)
                throw new IndigoRpcException(IndigoRpcFailure.HttpStatus, response.StatusCode);
            if (!string.Equals(response.Content.Headers.ContentType?.MediaType, "application/json", StringComparison.OrdinalIgnoreCase))
                throw Protocol();
            return await ReadResult(response.Content, function.Result, id, cancellationToken, linked.Token).ConfigureAwait(false);
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        { throw new OperationCanceledException(cancellationToken); }
        catch (OperationCanceledException) when (timer.IsCancellationRequested)
        { throw new IndigoRpcException(IndigoRpcFailure.TransportTimeout); }
        catch (Exception e) when (e is HttpRequestException or IOException)
        { throw new IndigoRpcException(IndigoRpcFailure.Transport); }
    }

    private static byte[] BuildBody(string id, IndigoFunction function, ReadOnlySpan<IndigoValue> args, int timeout)
    {
        using var body = new MemoryStream();
        using (var writer = new Utf8JsonWriter(body))
        {
            writer.WriteStartObject();
            writer.WriteString("jsonrpc", "2.0");
            writer.WriteString("id", id);
            writer.WriteString("method", "indigo.invoke");
            writer.WriteStartObject("params");
            writer.WriteString("function", function.Id);
            writer.WriteNumber("timeoutMs", timeout);
            writer.WriteStartObject("contract");
            if (function.Result.Aggregate is not null || function.Parameters.Any(p => p.Type.Aggregate is not null))
                writer.WriteNumber("schema", 2);
            writer.WriteStartArray("version");
            writer.WriteNumberValue(function.Version.Major);
            writer.WriteNumberValue(function.Version.Minor);
            writer.WriteNumberValue(function.Version.Patch);
            writer.WriteEndArray();
            writer.WriteStartArray("parameters");
            foreach (var param in function.Parameters)
            {
                writer.WriteStartArray();
                writer.WriteStringValue(param.Name);
                WriteType(writer, param.Type);
                writer.WriteEndArray();
            }
            writer.WriteEndArray();
            writer.WritePropertyName("result");
            WriteType(writer, function.Result);
            writer.WriteEndObject();
            writer.WriteStartArray("args");
            for (int i = 0; i < args.Length; ++i)
                WriteValue(writer, args[i], function.Parameters[i].Type);
            writer.WriteEndArray();
            writer.WriteEndObject();
            writer.WriteEndObject();
        }
        if (body.Length > RequestLimit) throw new IndigoException(IndigoErrorCode.InvalidArgument);
        return body.ToArray();
    }

    private static void WriteType(Utf8JsonWriter writer, IndigoType type)
    {
        writer.WriteStartArray();
        writer.WriteNumberValue((int)type.Scalar);
        writer.WriteBooleanValue(type.Nullable);
        if (type.Scalar == IndigoScalar.Array)
            WriteType(writer, type.Aggregate?.Element ?? throw new InvalidOperationException("Missing array element type"));
        if (type.Scalar == IndigoScalar.Record)
        {
            var record = type.Aggregate ?? throw new InvalidOperationException("Missing record type");
            writer.WriteStringValue(record.Name);
            writer.WriteStartArray();
            foreach (var field in record.Fields)
            {
                writer.WriteStartArray();
                writer.WriteStringValue(field.Name);
                WriteType(writer, field.Type);
                writer.WriteEndArray();
            }
            writer.WriteEndArray();
        }
        writer.WriteEndArray();
    }

    private static void WriteValue(Utf8JsonWriter writer, IndigoValue value, IndigoType type)
    {
        if (value.IsNull)
        {
            if (!type.Nullable) throw new IndigoException(IndigoErrorCode.InvalidArgument);
            writer.WriteNullValue();
            return;
        }
        switch (type.Scalar)
        {
            case IndigoScalar.Bool: writer.WriteBooleanValue(value.GetRequired<bool>()); break;
            case IndigoScalar.Char: writer.WriteNumberValue(value.GetRequired<Rune>().Value); break;
            case IndigoScalar.Int32: writer.WriteNumberValue(value.GetRequired<int>()); break;
            case IndigoScalar.UInt32: writer.WriteNumberValue(value.GetRequired<uint>()); break;
            case IndigoScalar.Int64: writer.WriteStringValue(value.GetRequired<long>().ToString(CultureInfo.InvariantCulture)); break;
            case IndigoScalar.UInt64: writer.WriteStringValue(value.GetRequired<ulong>().ToString(CultureInfo.InvariantCulture)); break;
            case IndigoScalar.Float32:
                var f = value.GetRequired<float>();
                if (!float.IsFinite(f)) throw new IndigoException(IndigoErrorCode.InvalidArgument);
                writer.WriteNumberValue((double)f); break;
            case IndigoScalar.Float64:
                var d = value.GetRequired<double>();
                if (!double.IsFinite(d)) throw new IndigoException(IndigoErrorCode.InvalidArgument);
                writer.WriteNumberValue(d); break;
            case IndigoScalar.String: writer.WriteStringValue(value.GetRequired<string>()); break;
            case IndigoScalar.Bytes: writer.WriteBase64StringValue(value.GetRequired<ReadOnlyMemory<byte>>().Span); break;
            case IndigoScalar.Decimal: writer.WriteStringValue(value.GetRequired<IndigoDecimal>().Text); break;
            case IndigoScalar.Date: writer.WriteStringValue(value.GetRequired<IndigoDate>().Text); break;
            case IndigoScalar.Time: writer.WriteStringValue(value.GetRequired<IndigoTime>().Text); break;
            case IndigoScalar.DateTime: writer.WriteStringValue(value.GetRequired<IndigoDateTime>().Text); break;
            case IndigoScalar.Array:
                writer.WriteStartArray();
                foreach (var item in value.GetRequired<IndigoValue[]>())
                    WriteValue(writer, item, type.Aggregate!.Element!.Value);
                writer.WriteEndArray();
                break;
            case IndigoScalar.Record:
                var fields = type.Aggregate!.Fields;
                var values = value.GetRequired<IndigoValue[]>();
                if (values.Length != fields.Count) throw new InvalidOperationException("Invalid record field count");
                writer.WriteStartObject();
                for (int i = 0; i < values.Length; ++i)
                {
                    writer.WritePropertyName(fields[i].Name);
                    WriteValue(writer, values[i], fields[i].Type);
                }
                writer.WriteEndObject();
                break;
            default: throw new IndigoException(IndigoErrorCode.InvalidArgument);
        }
    }

    private static IndigoRpcException Protocol() => new(IndigoRpcFailure.Protocol);

    private static async Task<IndigoValue> ReadResult(HttpContent content, IndigoType expected, string id,
        CancellationToken callerToken, CancellationToken readToken)
    {
        if (content.Headers.ContentLength > ResponseLimit) throw new IndigoRpcException(IndigoRpcFailure.ResponseTooLarge);
        using var stream = await content.ReadAsStreamAsync(readToken).ConfigureAwait(false);
        using var body = new MemoryStream();
        var buffer = new byte[8192];
        for (;;)
        {
            int size = await stream.ReadAsync(buffer.AsMemory(), readToken).ConfigureAwait(false);
            if (size == 0) break;
            if (body.Length + size > ResponseLimit) throw new IndigoRpcException(IndigoRpcFailure.ResponseTooLarge);
            body.Write(buffer, 0, size);
        }
        try
        {
            using var json = JsonDocument.Parse(body.GetBuffer().AsMemory(0, (int)body.Length), new() { MaxDepth = 16 });
            var root = json.RootElement;
            if (root.ValueKind != JsonValueKind.Object || root.EnumerateObject().Count() != 3 ||
                !root.TryGetProperty("jsonrpc", out var version) || !version.ValueEquals("2.0") ||
                !root.TryGetProperty("id", out var received) || !received.ValueEquals(id)) throw Protocol();
            bool result = root.TryGetProperty("result", out var value);
            bool error = root.TryGetProperty("error", out var fault);
            if (result == error) throw Protocol();
            if (error)
            {
                if (fault.ValueKind != JsonValueKind.Object || fault.EnumerateObject().Count() != 2 ||
                    !fault.TryGetProperty("code", out var code) || !code.TryGetInt32(out int n) ||
                    !fault.TryGetProperty("message", out var message) || message.ValueKind != JsonValueKind.String)
                    throw Protocol();
                throw n switch
                {
                    -32601 => new IndigoException(IndigoErrorCode.NotFound),
                    -32602 => new IndigoException(IndigoErrorCode.InvalidArgument),
                    -32000 => new IndigoException(IndigoErrorCode.ExecutionFailed),
                    -32002 => new OperationCanceledException(callerToken),
                    -32003 => new IndigoDeadlineExceededException(),
                    -32004 => new IndigoException(IndigoErrorCode.ContractMismatch),
                    -32005 => new IndigoRpcException(IndigoRpcFailure.ResponseTooLarge),
                    _ => Protocol()
                };
            }
            return Decode(value, expected);
        }
        catch (Exception e) when (e is JsonException or FormatException or InvalidOperationException or OverflowException or ArgumentOutOfRangeException)
        { throw Protocol(); }
    }

    private static IndigoValue Decode(JsonElement value, IndigoType type)
    {
        if (value.ValueKind == JsonValueKind.Null)
            return type.Nullable || type.Scalar == IndigoScalar.Unit ? default : throw Protocol();
        string Text() => value.GetString() ?? throw Protocol();
        return type.Scalar switch
        {
            IndigoScalar.Bool => IndigoValue.From(value.GetBoolean()),
            IndigoScalar.Char => IndigoValue.From(new Rune(value.GetInt32())),
            IndigoScalar.Int32 => IndigoValue.From(value.GetInt32()),
            IndigoScalar.UInt32 => IndigoValue.From(value.GetUInt32()),
            IndigoScalar.Int64 => IndigoValue.From(Signed(Text())),
            IndigoScalar.UInt64 => IndigoValue.From(Unsigned(Text())),
            IndigoScalar.Float32 => value.TryGetSingle(out var f) && float.IsFinite(f) ? IndigoValue.From(f) : throw Protocol(),
            IndigoScalar.Float64 => value.TryGetDouble(out var d) && double.IsFinite(d) ? IndigoValue.From(d) : throw Protocol(),
            IndigoScalar.String => IndigoValue.From(Text()),
            IndigoScalar.Bytes => IndigoValue.From(DecodeBytes(Text())),
            IndigoScalar.Decimal => IndigoValue.From(new IndigoDecimal(Text())),
            IndigoScalar.Date => IndigoValue.From(new IndigoDate(Text())),
            IndigoScalar.Time => IndigoValue.From(new IndigoTime(Text())),
            IndigoScalar.DateTime => IndigoValue.From(new IndigoDateTime(Text())),
            IndigoScalar.Array => IndigoValue.FromFields(value.EnumerateArray()
                .Select(item => Decode(item, type.Aggregate!.Element!.Value)).ToArray()),
            IndigoScalar.Record => DecodeRecord(value, type.Aggregate!.Fields),
            _ => throw Protocol()
        };
    }

    private static IndigoValue DecodeRecord(JsonElement value, IReadOnlyList<IndigoParameter> fields)
    {
        if (value.ValueKind != JsonValueKind.Object || value.EnumerateObject().Count() != fields.Count)
            throw Protocol();
        var values = new IndigoValue[fields.Count];
        for (int i = 0; i < values.Length; ++i)
        {
            var field = fields[i];
            if (!value.TryGetProperty(field.Name, out var item)) throw Protocol();
            values[i] = Decode(item, field.Type);
        }
        return IndigoValue.FromFields(values);
    }

    private static long Signed(string text) =>
        long.TryParse(text, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out var n) &&
        n.ToString(CultureInfo.InvariantCulture) == text ? n : throw Protocol();

    private static ulong Unsigned(string text) =>
        ulong.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out var n) &&
        n.ToString(CultureInfo.InvariantCulture) == text ? n : throw Protocol();

    private static ReadOnlyMemory<byte> DecodeBytes(string text)
    {
        var bytes = Convert.FromBase64String(text);
        return Convert.ToBase64String(bytes) == text ? bytes : throw Protocol();
    }
}
