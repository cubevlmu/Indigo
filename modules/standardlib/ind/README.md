# 基础库

基础库通过普通 Indigo extern 声明导入。数学、字符串、控制台与断言分别放在 `math.ind`、`text.ind`、`console.ind`、`assert.ind`。

```indigo
import "../modules/standardlib/ind/math.ind"
import "../modules/standardlib/ind/text.ind"
import "../modules/standardlib/ind/console.ind"
import "../modules/standardlib/ind/assert.ind"

func main() : int {
    Assert.That(Text.Length("中😀") == 2, "Unicode scalar length")
    Console.PrintLine(Text.Slice("A中😀B", 1, 2))
    return Math.AbsInt(-7)
}
```

import 相对于当前源文件解析；上例适用于 `examples/` 中的源文件。标准示例为 [examples/stdlib.ind](../examples/stdlib.ind)：

```powershell
New-Item -ItemType Directory -Force build/examples | Out-Null
./build/bin/idcompiler.exe compile examples/stdlib.ind -o build/examples/stdlib.indi
./build/bin/indigo.exe build/examples/stdlib.indi --stdlib
# Hello, Indigo 中😀
# sqrt(81) = 9
# 10
```

`indigo --stdlib` 和 `indigod --stdlib` 显式启用绑定。服务将 Console 输出写入标准错误流。

## Math

| 函数 | 语义 |
|---|---|
| `AbsInt(int) : int` | 整数绝对值；最小 int 的溢出报错。 |
| `ClampInt(int, int, int) : int` | 限制在闭区间内；下界大于上界报错。 |
| `Abs(float64) : float64` | 浮点绝对值。 |
| `Sqrt(float64) : float64` | 平方根；负数报错。 |
| `Pow(float64, float64) : float64` | 幂；无效域或非有限结果报错。 |
| `Floor(float64) : float64` | 向负无穷取整。 |
| `Ceil(float64) : float64` | 向正无穷取整。 |

Math 浮点函数要求参数和结果为有限数；本库不实现 decimal 运算。

## Text

| 函数 | 语义 |
|---|---|
| `Length(string) : int` | UTF-8 Unicode scalar 数量；无效 UTF-8 报错。 |
| `ByteLength(string) : int` | 字节数。 |
| `Slice(string, start : int, length : int) : string` | 从零开始按 scalar 截取，严格检查范围；保留 NUL。 |
| `Contains(string, string) : bool` | 精确子串匹配。 |
| `StartsWith(string, string) : bool` | 精确前缀匹配。 |
| `EndsWith(string, string) : bool` | 精确后缀匹配。 |
| `TrimAscii(string) : string` | 删除首尾 ASCII 空白，保留内部文本及 Unicode 空白。 |
| `Split(string, string) : string[]` | 按非空分隔符从左到右切分，保留空段。空文本产生一个空字符串。 |
| `JoinWith(string[], string) : string` | 用分隔符连接全部元素。空数组返回空字符串，空分隔符直接拼接。 |
| `ToUpperAscii(string) : string` | 只变换 ASCII a–z，其余 UTF-8 字节保留。 |
| `ToLowerAscii(string) : string` | 只变换 ASCII A–Z，其余 UTF-8 字节保留。 |
| `FromInt(int64) : string` | 十进制整数文本。 |
| `FromFloat(float64) : string` | 不受 locale 影响的浮点文本。 |

`Length` / `Slice` 按 scalar 而非显示宽度或 grapheme cluster 计算；组合字符可能计为多个 scalar。`Slice` 的负索引/长度或超出范围均报错；起点等于长度时允许截取零个 scalar。Text 的匹配函数不做 Unicode 归一化、大小写折叠或 locale 变换，嵌入 NUL 不会截断。

## Temporal

导入 `temporal.ind`。日期采用公历 `YYYY-MM-DD`，年份范围 0001–9999。时间采用 `HH:MM:SS`，可跟 1–9 位小数秒。日期时间用 `T` 连接日期和时间，可附 `Z` 或 `±HH:MM`。格式化保留小数位和偏移，日期运算按日历天计算。

| 函数 | 语义 |
|---|---|
| `ParseDate` / `FormatDate` | 在 `string` 与 `date` 间转换。拒绝无效日历日期。 |
| `AddDays(date, int) : date` | 可正向或反向移动，结果超出年份范围时报错。 |
| `ParseTime` / `FormatTime` | 在 `string` 与 `time` 间转换。秒范围为 00–59。 |
| `ParseDateTime` / `FormatDateTime` | 在 `string` 与 `datetime` 间转换，保留原有时区表示。 |

## Collections 与 Convert

导入 `collections.ind` 和 `convert.ind`。可将用户输入转为数据库查询参数，也可在 RPC 调用中传入整型数组。

| 函数 | 语义 |
|---|---|
| `Collections.DistinctInt(int[]) : int[]` | 按首次出现顺序去重。 |
| `Collections.TakeInt(int[], int) : int[]` | 取前 N 项。超出长度时返回全部，负数时报错。 |
| `Convert.ParseInt32(string) : int32`、`ParseInt64(string) : int64` | 解析完整的十进制文本，允许负号。空白、无效字符和溢出时报错。 |
| `Convert.TryParseInt32(string) : int32?` | 使用相同的 Int32 规则，无效输入返回 null。 |

## Console 与 Assert


- `Console.Print(string)`：输出原字符串，不自动加换行。
- `Console.PrintLine(string)`：输出字符串并追加换行。
- `Assert.That(bool, string)`：条件为 false 时抛出包含消息的 RuntimeError。

Console 接收字符串；其他值可先用 `Text.FromInt` / `FromFloat` 转换。默认输出为 `std::cout`，也可以由 C++ 宿主注入流：

```cpp
#include "indigo/Standardlib.hpp"
#include <sstream>

std::ostringstream output;
auto vm = indigo::Runtime::load(binaryBytes);
indigo::bindStandardLibrary(vm, {.output = &output});
auto result = vm.call("main");
```

流必须比绑定活得更久。绑定只处理模块实际声明的已知库函数，并在安装回调前检查它们的完整签名；未知的自定义 extern 仍由宿主自行绑定。标准库签名检查失败时不提交这一组绑定。

标准库绑定由 `IdStdLib` 提供，并链接 `IdRuntime`。需要 SQLite 的宿主也链接 `indigo_runtime_sqlite`。标准库绑定头文件和实现位于 `modules/standardlib/src/indigo/`。
