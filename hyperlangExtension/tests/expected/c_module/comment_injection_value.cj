package my_module

// String value: macro */ payload /*
public const V10_MACRO_STR: VArray<UInt8, $20> = [109, 97, 99, 114, 111, 32, 42, 47, 32, 112, 97, 121, 108, 111, 97,
    100, 32, 47, 42, 0]

public const V11_MACRO_INT: Int64 = 11

// V5: 顶层 const 指针（char * const）字符串含 */ 与 /*，
//     求值结果进入 "// String value:" 行注释。
// String value: */ INJECTED_CODE /*
public const V5ConstStr: VArray<UInt8, $20> = [42, 47, 32, 73, 78, 74, 69, 67, 84, 69, 68, 95, 67, 79, 68, 69, 32, 47,
    42, 0]

// V6: 顶层 const 指针含 \n 转义，求值后字符串内含换行符（字节 0x0A）。
// String value: line1\nline2 */ tail
public const V6MultilineStr: VArray<UInt8, $20> = [108, 105, 110, 101, 49, 10, 108, 105, 110, 101, 50, 32, 42, 47, 32,
    116, 97, 105, 108, 0]

// V7: 顶层 const 指针同时含换行、*/ 与 /* 组合载荷。
// String value: a\nb */ c /* d
public const V7ComboStr: VArray<UInt8, $14> = [97, 10, 98, 32, 42, 47, 32, 99, 32, 47, 42, 32, 100, 0]

// V8: static 顶层 const 指针，存储类说明符不影响求值结果。
// String value: static */ payload /*
public const V8StaticStr: VArray<UInt8, $21> = [115, 116, 97, 116, 105, 99, 32, 42, 47, 32, 112, 97, 121, 108, 111, 97,
    100, 32, 47, 42, 0]

// V14: 顶层 const 指针无载荷基线，验证正常字符串值注释输出。
// String value: plain value
public const V14PlainStr: VArray<UInt8, $12> = [112, 108, 97, 105, 110, 32, 118, 97, 108, 117, 101, 0]

// V15: const char 数组（const char[]）字符串初始化，求值后生成 VArray<UInt8> 常量。
// String value: arr */ x
public const V15Arr: VArray<UInt8, $9> = [97, 114, 114, 32, 42, 47, 32, 120, 0]
