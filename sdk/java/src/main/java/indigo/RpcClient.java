package indigo;

import com.google.gson.Gson;
import com.google.gson.GsonBuilder;
import com.google.gson.JsonArray;
import com.google.gson.JsonElement;
import com.google.gson.JsonObject;
import com.google.gson.JsonParseException;
import com.google.gson.JsonPrimitive;
import com.google.gson.JsonDeserializer;
import com.google.gson.JsonNull;
import com.google.gson.JsonSerializer;
import com.google.gson.Strictness;
import com.google.gson.reflect.TypeToken;
import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.net.ProxySelector;
import java.net.URI;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.net.http.HttpTimeoutException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.time.Duration;
import java.util.Base64;
import java.util.List;
import java.util.UUID;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.Flow;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;
import java.util.concurrent.atomic.AtomicReference;

public final class RpcClient {
    private static final int REQUEST_LIMIT = 64 * 1024;
    private static final int RESPONSE_LIMIT = 1024 * 1024;
    private static final Gson JSON = new GsonBuilder().setStrictness(Strictness.STRICT).serializeNulls().create();
    private static final Gson TYPED = new GsonBuilder().setStrictness(Strictness.STRICT).serializeNulls()
            .registerTypeAdapter(byte[].class, (JsonSerializer<byte[]>) (value, type, context) -> bytes(value))
            .registerTypeAdapter(byte[].class, (JsonDeserializer<byte[]>) (value, type, context) -> {
                if (!value.isJsonPrimitive() || !value.getAsJsonPrimitive().isString()) throw new JsonParseException("Expected Bytes");
                String text = value.getAsString();
                byte[] decoded = Base64.getDecoder().decode(text);
                if (!bytes(decoded).getAsString().equals(text)) throw new JsonParseException("Invalid Bytes encoding");
                return decoded;
            }).create();
    private final URI endpoint;
    private final String token;
    private final long transportTimeoutMs;
    private final HttpClient http = HttpClient.newBuilder()
            .connectTimeout(Duration.ofSeconds(10)).followRedirects(HttpClient.Redirect.NEVER)
            .proxy(ProxySelector.of(null)).version(HttpClient.Version.HTTP_1_1).build();

    public RpcClient(URI endpoint, String token) {
        this(endpoint, token, Duration.ofSeconds(35));
    }

    public RpcClient(URI endpoint, String token, Duration transportTimeout) {
        boolean secure = "https".equalsIgnoreCase(endpoint.getScheme());
        boolean loopback = "http".equalsIgnoreCase(endpoint.getScheme()) && "127.0.0.1".equals(endpoint.getHost());
        if ((!secure && !loopback) || endpoint.getHost() == null || !"/rpc".equals(endpoint.getRawPath()) ||
                endpoint.getUserInfo() != null || endpoint.getQuery() != null || endpoint.getFragment() != null) {
            throw new IllegalArgumentException("Expected an HTTPS /rpc endpoint or http://127.0.0.1:<port>/rpc");
        }
        if (!token.matches("[A-Za-z0-9_-]{32,256}")) throw new IllegalArgumentException("Invalid bearer token");
        transportTimeoutMs = transportTimeout.toMillis();
        if (transportTimeoutMs <= 0) throw new IllegalArgumentException("Transport timeout must be at least one millisecond");
        this.endpoint = endpoint;
        this.token = token;
    }

    public static JsonPrimitive int64(long value) { return new JsonPrimitive(Long.toString(value)); }
    public static JsonPrimitive uint64(long bits) { return new JsonPrimitive(Long.toUnsignedString(bits)); }
    public static JsonPrimitive bytes(byte[] value) { return new JsonPrimitive(Base64.getEncoder().encodeToString(value)); }

    /** Used by generated Java bindings to preserve Indigo's wire types. */
    public <T> T invokeTyped(String function, Object[] arguments, JsonObject contract, TypeToken<T> result, int timeoutMs)
            throws IOException, InterruptedException {
        var values = new JsonArray(arguments.length);
        var parameters = contract.getAsJsonArray("parameters");
        if (arguments.length != parameters.size()) throw new IllegalArgumentException("Incorrect argument count");
        for (int i = 0; i < arguments.length; ++i) {
            var type = parameters.get(i).getAsJsonArray().get(1).getAsJsonArray();
            values.add(convert(TYPED.toJsonTree(arguments[i]), type, true));
        }
        var response = invoke(function, values, contract, timeoutMs);
        try {
            return TYPED.fromJson(convert(response, contract.getAsJsonArray("result"), false), result);
        } catch (IllegalArgumentException | JsonParseException error) {
            throw protocol();
        }
    }

    private static JsonElement convert(JsonElement value, JsonArray type, boolean argument) {
        int scalar = type.get(0).getAsInt();
        if (value.isJsonNull() && (scalar == 0 || type.get(1).getAsBoolean())) return JsonNull.INSTANCE;
        if (scalar == 15 && value.isJsonArray()) {
            var items = new JsonArray();
            for (var item : value.getAsJsonArray())
                items.add(convert(item, type.get(2).getAsJsonArray(), argument));
            return items;
        }
        if (scalar == 16 && value.isJsonObject()) {
            var supplied = value.getAsJsonObject();
            var expected = type.get(3).getAsJsonArray();
            var fields = new JsonObject();
            if (supplied.size() == expected.size()) {
                for (var entry : expected) {
                    var field = entry.getAsJsonArray();
                    var name = field.get(0).getAsString();
                    if (!supplied.has(name)) throw new IllegalArgumentException("Missing Indigo record field");
                    fields.add(name, convert(supplied.get(name), field.get(1).getAsJsonArray(), argument));
                }
                return fields;
            }
        }
        if (value.isJsonPrimitive()) {
            var primitive = value.getAsJsonPrimitive();
            if (scalar == 1 && primitive.isBoolean()) return value;
            if ((scalar == 4 || scalar == 6) && argument && primitive.isNumber())
                return new JsonPrimitive(primitive.getAsString());
            if ((scalar == 4 || scalar == 6) && !argument && primitive.isString()) {
                var text = primitive.getAsString();
                var canonical = scalar == 4 ? Long.toString(Long.parseLong(text))
                        : Long.toUnsignedString(Long.parseUnsignedLong(text));
                if (text.equals(canonical)) return value;
            }
            if ((scalar == 2 || scalar == 3 || scalar == 5) && primitive.isNumber()) {
                String text = primitive.getAsString();
                long number = Long.parseLong(text);
                boolean inRange = switch (scalar) {
                    case 2 -> number >= 0 && number <= 0x10ffff && (number < 0xd800 || number > 0xdfff);
                    case 3 -> number >= Integer.MIN_VALUE && number <= Integer.MAX_VALUE;
                    default -> number >= 0 && number <= 0xffffffffL;
                };
                if (inRange && text.equals(Long.toString(number))) return value;
            }
            if ((scalar == 7 || scalar == 8) && primitive.isNumber()) {
                double number = primitive.getAsDouble();
                if (Double.isFinite(number) && (scalar == 8 || Math.abs(number) <= Float.MAX_VALUE)) return value;
            }
            if (scalar >= 9 && scalar <= 14 && primitive.isString()) return value;
        }
        throw new IllegalArgumentException("Value does not match Indigo contract type");
    }

    /** Contract is the contract object for this function from IndigoBind, or null for legacy requests. */
    public JsonElement invoke(String function, JsonArray arguments, JsonObject contract, int timeoutMs)
            throws IOException, InterruptedException {
        if (function.isBlank() || arguments.size() > 64 || timeoutMs < 1 || timeoutMs > 30_000)
            throw new IllegalArgumentException("Invalid RPC arguments or timeout");
        String id = UUID.randomUUID().toString();
        JsonObject params = new JsonObject();
        params.addProperty("function", function);
        params.add("args", arguments);
        params.addProperty("timeoutMs", timeoutMs);
        if (contract != null) params.add("contract", contract);
        JsonObject envelope = new JsonObject();
        envelope.addProperty("jsonrpc", "2.0");
        envelope.addProperty("id", id);
        envelope.addProperty("method", "indigo.invoke");
        envelope.add("params", params);
        byte[] data = JSON.toJson(envelope).getBytes(StandardCharsets.UTF_8);
        if (data.length > REQUEST_LIMIT) throw new IllegalArgumentException("RPC request exceeds 64 KiB");
        var body = new AtomicReference<>(new ByteArrayInputStream(data));
        var publisher = HttpRequest.BodyPublishers.fromPublisher(
                HttpRequest.BodyPublishers.ofInputStream(() -> body.getAndSet(null)), data.length);
        var request = HttpRequest.newBuilder(endpoint).header("Authorization", "Bearer " + token)
                .header("Content-Type", "application/json").POST(publisher).build();
        var pending = http.sendAsync(request, info -> info.statusCode() == 200
                ? new BoundedBody()
                : HttpResponse.BodySubscribers.replacing(new byte[0]));
        try {
            var response = pending.get(transportTimeoutMs, TimeUnit.MILLISECONDS);
            if (response.statusCode() != 200) throw new HttpError(response.statusCode());
            String type = response.headers().firstValue("Content-Type").orElse("").split(";", 2)[0].trim();
            if (!type.equalsIgnoreCase("application/json")) throw protocol();
            return readResponse(response.body(), id);
        } catch (InterruptedException error) {
            pending.cancel(true);
            throw error;
        } catch (TimeoutException error) {
            pending.cancel(true);
            throw new HttpTimeoutException("Indigo RPC transport timeout");
        } catch (ExecutionException error) {
            if (error.getCause() instanceof IOException cause) throw cause;
            throw new IOException("Indigo RPC transport failed", error.getCause());
        }
    }

    private static JsonElement readResponse(byte[] bytes, String id) throws IOException {
        try {
            String text = StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(bytes)).toString();
            JsonObject response = JSON.fromJson(text, JsonObject.class);
            if (response == null || response.size() != 3 ||
                    !new JsonPrimitive("2.0").equals(response.get("jsonrpc")) ||
                    !new JsonPrimitive(id).equals(response.get("id")) ||
                    response.has("error") == response.has("result")) throw protocol();
            if (response.has("result")) return response.get("result");
            JsonObject fault = response.getAsJsonObject("error");
            var code = fault.getAsJsonPrimitive("code");
            var message = fault.getAsJsonPrimitive("message");
            if (fault.size() != 2 || code == null || !code.isNumber() || message == null || !message.isString())
                throw protocol();
            throw new RpcError(code.getAsBigDecimal().intValueExact(), message.getAsString());
        } catch (JsonParseException | IllegalStateException | ClassCastException | ArithmeticException error) {
            throw protocol();
        }
    }

    private static IOException protocol() { return new IOException("Invalid Indigo RPC response"); }

    public static final class RpcError extends IOException {
        public final int code;
        private RpcError(int code, String message) {
            super(message);
            this.code = code;
        }
    }

    public static final class HttpError extends IOException {
        public final int statusCode;
        private HttpError(int statusCode) {
            super("Indigo RPC HTTP status " + statusCode);
            this.statusCode = statusCode;
        }
    }

    private static final class BoundedBody implements HttpResponse.BodySubscriber<byte[]> {
        private final HttpResponse.BodySubscriber<byte[]> delegate = HttpResponse.BodySubscribers.ofByteArray();
        private Flow.Subscription subscription;
        private long received;

        @Override public java.util.concurrent.CompletionStage<byte[]> getBody() { return delegate.getBody(); }
        @Override public void onSubscribe(Flow.Subscription value) {
            subscription = value;
            delegate.onSubscribe(value);
        }
        @Override public void onNext(List<ByteBuffer> buffers) {
            for (ByteBuffer buffer : buffers) received += buffer.remaining();
            if (received > RESPONSE_LIMIT) {
                subscription.cancel();
                delegate.onError(new IOException("Indigo RPC response exceeds 1 MiB"));
                return;
            }
            delegate.onNext(buffers);
        }
        @Override public void onError(Throwable error) { delegate.onError(error); }
        @Override public void onComplete() { delegate.onComplete(); }
    }
}
