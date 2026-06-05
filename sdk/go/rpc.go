// Package indigo provides an HTTP JSON-RPC client for IndigoServe.
package indigo

import (
	"bytes"
	"context"
	"crypto/rand"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"mime"
	"net/http"
	"net/url"
	"strconv"
	"strings"
	"time"
)

const requestLimit = 64 * 1024
const responseLimit = 1024 * 1024

var ErrProtocol = errors.New("invalid Indigo RPC response")
var ErrResponseTooLarge = errors.New("Indigo RPC response exceeds 1 MiB")

// RPCError is an application error returned by IndigoServe.
type RPCError struct {
	Code    int    `json:"code"`
	Message string `json:"message"`
}

func (e *RPCError) Error() string { return fmt.Sprintf("Indigo RPC %d: %s", e.Code, e.Message) }

type HTTPError struct{ StatusCode int }

func (e *HTTPError) Error() string { return fmt.Sprintf("Indigo RPC HTTP status %d", e.StatusCode) }

// Int64 and Uint64 use decimal strings on the wire.
type Int64 int64
type Uint64 uint64

func (n Int64) MarshalJSON() ([]byte, error)  { return json.Marshal(strconv.FormatInt(int64(n), 10)) }
func (n Uint64) MarshalJSON() ([]byte, error) { return json.Marshal(strconv.FormatUint(uint64(n), 10)) }

func (n *Int64) UnmarshalJSON(data []byte) error {
	var text string
	if json.Unmarshal(data, &text) != nil {
		return ErrProtocol
	}
	value, err := strconv.ParseInt(text, 10, 64)
	if err != nil || strconv.FormatInt(value, 10) != text {
		return ErrProtocol
	}
	*n = Int64(value)
	return nil
}

func (n *Uint64) UnmarshalJSON(data []byte) error {
	var text string
	if json.Unmarshal(data, &text) != nil {
		return ErrProtocol
	}
	value, err := strconv.ParseUint(text, 10, 64)
	if err != nil || strconv.FormatUint(value, 10) != text {
		return ErrProtocol
	}
	*n = Uint64(value)
	return nil
}

// Function describes an exported function. Contract can be read directly from
// a function entry in IndigoBind's contract-json output.
type Function struct {
	Name     string          `json:"function"`
	Contract json.RawMessage `json:"contract,omitempty"`
}

// Client is safe for concurrent use. Pass a context to set a per-call deadline.
type Client struct {
	endpoint string
	token    string
	http     *http.Client
}

// InvokeAs decodes a result into the type chosen by the binding generator.
func InvokeAs[T any](ctx context.Context, client *Client, fn Function, args []any) (T, error) {
	var result T
	data, err := client.Invoke(ctx, fn, args, 0)
	if err != nil {
		return result, err
	}
	if len(fn.Contract) != 0 {
		var descriptor struct{ Result []json.RawMessage }
		if json.Unmarshal(fn.Contract, &descriptor) != nil || !matchesShape(data, descriptor.Result) {
			return result, ErrProtocol
		}
	}
	if err = json.Unmarshal(data, &result); err != nil {
		return result, fmt.Errorf("%w: %v", ErrProtocol, err)
	}
	return result, nil
}

func matchesShape(value json.RawMessage, shape []json.RawMessage) bool {
	var kind int
	var nullable bool
	if len(shape) < 2 || json.Unmarshal(shape[0], &kind) != nil || json.Unmarshal(shape[1], &nullable) != nil {
		return false
	}
	if bytes.Equal(bytes.TrimSpace(value), []byte("null")) {
		return nullable || kind == 0
	}
	switch kind {
	case 2:
		var code int
		return json.Unmarshal(value, &code) == nil && code >= 0 && code <= 0x10ffff &&
			(code < 0xd800 || code > 0xdfff)
	case 11:
		var text string
		if json.Unmarshal(value, &text) != nil {
			return false
		}
		data, err := base64.StdEncoding.DecodeString(text)
		return err == nil && base64.StdEncoding.EncodeToString(data) == text
	case 15:
		var elements []json.RawMessage
		var element []json.RawMessage
		if len(shape) != 3 || json.Unmarshal(value, &elements) != nil || json.Unmarshal(shape[2], &element) != nil {
			return false
		}
		for _, item := range elements {
			if !matchesShape(item, element) {
				return false
			}
		}
	case 16:
		var fields map[string]json.RawMessage
		var expected [][]json.RawMessage
		if len(shape) != 4 || json.Unmarshal(value, &fields) != nil || json.Unmarshal(shape[3], &expected) != nil ||
			len(fields) != len(expected) {
			return false
		}
		for _, field := range expected {
			var name string
			var fieldType []json.RawMessage
			if len(field) != 2 || json.Unmarshal(field[0], &name) != nil || json.Unmarshal(field[1], &fieldType) != nil {
				return false
			}
			item, exists := fields[name]
			if !exists || !matchesShape(item, fieldType) {
				return false
			}
		}
	default:
		return kind > 0 && kind <= 14
	}
	return true
}

// InvokeUnit checks that the call returned the JSON null used for Unit.
func InvokeUnit(ctx context.Context, client *Client, fn Function, args []any) error {
	result, err := client.Invoke(ctx, fn, args, 0)
	if err != nil {
		return err
	}
	if !bytes.Equal(bytes.TrimSpace(result), []byte("null")) {
		return ErrProtocol
	}
	return nil
}

func NewClient(endpoint, token string) (*Client, error) {
	parsed, err := url.Parse(endpoint)
	if err != nil || parsed.Hostname() == "" || parsed.Path != "/rpc" || parsed.EscapedPath() != "/rpc" ||
		parsed.User != nil || parsed.RawQuery != "" || parsed.ForceQuery || strings.Contains(endpoint, "#") ||
		(parsed.Scheme != "https" && !(parsed.Scheme == "http" && parsed.Hostname() == "127.0.0.1")) {
		return nil, errors.New("expected an HTTPS /rpc endpoint or http://127.0.0.1:<port>/rpc")
	}
	if len(token) < 32 || len(token) > 256 || strings.ContainsFunc(token, func(c rune) bool {
		return !(c >= 'A' && c <= 'Z' || c >= 'a' && c <= 'z' || c >= '0' && c <= '9' || c == '-' || c == '_')
	}) {
		return nil, errors.New("expected a 32–256 character URL-safe token")
	}
	return &Client{endpoint: parsed.String(), token: token, http: &http.Client{
		Transport: &http.Transport{DisableKeepAlives: true},
		Timeout:   35 * time.Second,
		CheckRedirect: func(*http.Request, []*http.Request) error {
			return http.ErrUseLastResponse
		},
	}}, nil
}

// Invoke uses the JSON-RPC wire values: use Int64/Uint64 for wide integers,
// strings for Decimal and temporal values, and []byte for non-null Bytes.
// A nil argument is JSON null. Unit returns the JSON literal null.
func (c *Client) Invoke(ctx context.Context, function Function, args []any, timeout time.Duration) (json.RawMessage, error) {
	if timeout == 0 {
		timeout = 5 * time.Second
	}
	if function.Name == "" || len(args) > 64 || timeout < time.Millisecond || timeout > 30*time.Second ||
		timeout%time.Millisecond != 0 {
		return nil, errors.New("invalid Indigo RPC arguments or timeout")
	}
	if args == nil {
		args = []any{}
	}
	var entropy [16]byte
	if _, err := rand.Read(entropy[:]); err != nil {
		return nil, err
	}
	id := hex.EncodeToString(entropy[:])
	payload := struct {
		Version string `json:"jsonrpc"`
		ID      string `json:"id"`
		Method  string `json:"method"`
		Params  struct {
			Function
			Args    []any `json:"args"`
			Timeout int64 `json:"timeoutMs"`
		} `json:"params"`
	}{Version: "2.0", ID: id, Method: "indigo.invoke"}
	payload.Params.Function, payload.Params.Args, payload.Params.Timeout = function, args, timeout.Milliseconds()
	body, err := json.Marshal(payload)
	if err != nil {
		return nil, err
	}
	if len(body) > requestLimit {
		return nil, errors.New("Indigo RPC request exceeds 64 KiB")
	}
	request, err := http.NewRequestWithContext(ctx, http.MethodPost, c.endpoint, bytes.NewReader(body))
	if err != nil {
		return nil, err
	}
	request.GetBody = nil
	request.Header.Set("Content-Type", "application/json")
	request.Header.Set("Authorization", "Bearer "+c.token)
	response, err := c.http.Do(request)
	if err != nil {
		return nil, err
	}
	defer response.Body.Close()
	if response.StatusCode != http.StatusOK {
		return nil, &HTTPError{response.StatusCode}
	}
	mediaType, _, err := mime.ParseMediaType(response.Header.Get("Content-Type"))
	if err != nil || mediaType != "application/json" {
		return nil, ErrProtocol
	}
	if response.ContentLength > responseLimit {
		return nil, ErrResponseTooLarge
	}
	data, err := io.ReadAll(io.LimitReader(response.Body, responseLimit+1))
	if err != nil {
		return nil, err
	}
	if len(data) > responseLimit {
		return nil, ErrResponseTooLarge
	}
	return decodeResponse(data, id)
}

func decodeResponse(data []byte, id string) (json.RawMessage, error) {
	var envelope struct {
		Version string          `json:"jsonrpc"`
		ID      string          `json:"id"`
		Result  json.RawMessage `json:"result"`
		Fault   json.RawMessage `json:"error"`
	}
	if json.Unmarshal(data, &envelope) != nil || envelope.Version != "2.0" || envelope.ID != id ||
		(envelope.Result == nil) == (envelope.Fault == nil) {
		return nil, ErrProtocol
	}
	if envelope.Fault == nil {
		return envelope.Result, nil
	}
	var fault RPCError
	if json.Unmarshal(envelope.Fault, &fault) != nil || fault.Code == 0 || fault.Message == "" {
		return nil, ErrProtocol
	}
	if fault.Code == -32005 {
		return nil, ErrResponseTooLarge
	}
	return nil, &fault
}
