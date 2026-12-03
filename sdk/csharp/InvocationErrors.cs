namespace Indigo.Sdk;

public enum IndigoErrorCode : uint
{
    AbiMismatch = 1, InvalidModule = 2, Configuration = 3, Conflict = 4,
    NotFound = 5, InvalidArgument = 6, ExecutionFailed = 7, Cancelled = 8,
    DeadlineExceeded = 9, ContractMismatch = 10, InternalError = 11
}

public sealed class IndigoException(IndigoErrorCode code) : Exception($"Indigo call failed: {code}")
{
    public IndigoErrorCode Code { get; } = code;
}

public sealed class IndigoDeadlineExceededException() : TimeoutException("Indigo execution deadline exceeded");
