// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

// 本文件覆盖：字符串常量在生成代码中的注释输出安全性。
//
// 顶层 const 字符串指针（char * const）经 clang 求值后，结果以
// "// String value:" 行注释输出；字符串常量同时生成 VArray<UInt8> 常量。
// 载荷中的定位符与转义字符需保持在 // 行注释内。
//
// 非 const 全局变量不生成绑定；const char 数组与字符串宏均生成 VArray<UInt8> 常量。
//
// 说明：C 块注释内不能出现字面闭合定界符，故描述性注释统一使用 //，
// 载荷只出现在字符串字面量与 // 行注释中。

// V1: 非 const char* 带初始化，字符串含 */ 与 /*；非 const 全局变量不生成绑定。
char *V1EvilStr = "*/ INJECTED_CODE /*";

// V2: 非 const int 带初始化（无载荷基线）；非 const 全局变量不生成绑定。
int V2Counter = 42;

/**
 * V3: 非 const 变量前的 Doxygen 注释（载荷 /*）；非 const 全局变量不生成绑定。
 */
double V3Ratio = 1.5;

// V4: 非 const 指针带地址初始化；非 const 全局变量不生成绑定。
int V4Base = 0;
int *V4Ptr = &V4Base;

// V5: 顶层 const 指针（char * const）字符串含 */ 与 /*，
//     求值结果进入 "// String value:" 行注释。
char * const V5ConstStr = "*/ INJECTED_CODE /*";

// V6: 顶层 const 指针含 \n 转义，求值后字符串内含换行符（字节 0x0A）。
char * const V6MultilineStr = "line1\nline2 */ tail";

// V7: 顶层 const 指针同时含换行、*/ 与 /* 组合载荷。
char * const V7ComboStr = "a\nb */ c /* d";

// V8: static 顶层 const 指针，存储类说明符不影响求值结果。
static char * const V8StaticStr = "static */ payload /*";

// V9: 底层 const 指针（const char *）字符串含载荷；顶层非 const，不生成绑定。
const char *V9UnderlyingConst = "under */ lying /*";

// V10: 字符串宏含 */ 载荷，宏经 fallback TU 求值后生成 VArray<UInt8> 常量。
#define V10_MACRO_STR "macro */ payload /*"

// V11: 整数宏基线（无载荷），验证宏求值机制本身工作正常。
#define V11_MACRO_INT 11

// V12: 非 const 数组变量带初始化列表；非 const 全局变量不生成绑定。
int V12Arr[3] = {1, 2, 3};

// V13: 非 const char 数组用字符串字面量初始化；非 const 全局变量不生成绑定。
char V13Buf[8] = "ab*/cd";

// V14: 顶层 const 指针无载荷基线，验证正常字符串值注释输出。
char * const V14PlainStr = "plain value";

// V15: const char 数组（const char[]）字符串初始化，求值后生成 VArray<UInt8> 常量。
const char V15Arr[] = "arr */ x";
