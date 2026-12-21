package my_module

public const X16_MACRO: Int64 = 16

public const X17_MACRO: Int64 = 17

// X1: 普通单行注释（含 */ 载荷），按 // 行注释输出。
// X1 第二行普通注释，含 /* 载荷。
@C
public struct X1Node {
    // X2: struct 字段前的普通注释（含 */ 载荷），按 // 行注释输出。
    public var value: Int32
    // X3: 字段后的普通块注释（含 /* 载荷），按 // 行注释输出。
    // X3 normal block comment with /* opener
    public var next: Int32
    public init(value: Int32, next: Int32) {
        this.value = value
        this.next = next
    }
}

// X6: 函数前的普通注释（含 */ 载荷），按 // 行注释输出。
foreign func X6Func(): Unit

// X7: 函数前的 /// Doxygen（载荷 */），绑定 → 输出。
foreign func X7Func(): Unit

// X9: enum 成员后的尾随 Doxygen 块注释（载荷 /*），绑定到 X8_A。
public const X8Mode_X8_A: X8Mode = 0

// X10: enum 成员后的尾随 /// 注释（含 */ 载荷），绑定到 X8_B。
public const X8Mode_X8_B: X8Mode = 1

public const X8Mode_X8_C: X8Mode = 2

// X8: enum 前普通注释，按 // 行注释输出。
public type X8Mode = UInt32

// X11: struct 字段后的尾随 Doxygen 注释。
@C
public struct X11Pair {
    // X11: 字段 a 后的尾随 Doxygen（载荷 /*）。
    public var a: Int32
    // X12: 字段 b 后的尾随 ///（含 */ 载荷）。
    public var b: Int32
    public init(a: Int32, b: Int32) {
        this.a = a
        this.b = b
    }
}

// X13: typedef 前普通注释（含 */），按 // 行注释输出。
public type X13Int = Int32

// X14: typedef 前的 Doxygen 块注释（载荷 /*），绑定 → 输出。
public type X14Real = Float64

// X21: 成员 A 的 /// 注释（载荷 */）。
public const X21Cascade_X21_A: X21Cascade = 0

public const X21Cascade_X21_B: X21Cascade = 1

// X21: enum 成员注释错挂场景：X21_A 带 /// 注释，X21_B 无注释。
public type X21Cascade = UInt32

// X22: struct 字段注释错挂场景：字段 a 带 /// 注释，字段 b 无注释。
@C
public struct X22Fields {
    // X22: 字段 a 的 /// 注释（载荷 */）。
    public var a: Int32
    public var b: Int32
    public init(a: Int32, b: Int32) {
        this.a = a
        this.b = b
    }
}
