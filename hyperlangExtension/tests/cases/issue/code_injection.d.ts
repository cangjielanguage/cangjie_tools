// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.
// Test case: generated-code injection - d.ts-derived text (enum member names, enum values, property names,
// @default) must be escaped or allowlisted when spliced into generated Cangjie source, so it cannot escape
// string literals or identifiers.
// Covered paths:
//   - trans_enum.cj: string-named members -> identifier allowlist + keyword escaping;
//     enum values -> string literal escaping
//   - trans_object.cj: string-named properties -> escaped obj["..."] literals + cjKey allowlist
//   - common.cj: @default accepts safe literals only, expressions are rejected
//   - backward compatibility: single-quoted/unquoted string enum values keep their members

export enum CodeInjectionEnum {
    "a\"; import std.process.*; //" = 1,
    "class" = 2,
    B = 3,
    "c-d" = 'x"); //',
    D = "y\"; code(); //",
    E = 5
}

export interface CodeInjectionProps {
    "k\"; import std.process.*; //": string;
    normalProp: number;
    /// @default "a"+evil()+"1"
    exprProp?: boolean;
    /// @default 42.0
    numProp?: number;
    /// @default "quoted value"
    strProp?: string;
    /// @default true
    boolProp?: boolean;
    /// @default 1_000.0
    groupedNumProp?: number;
    /// @default .5
    leadingDotProp?: number;
    /// @default "a\"b"
    escapedStrProp?: string;
    /// @default "a\\", evil(); //
    trailingTokenProp?: string;
    /// @default 1.5f64
    suffixProp?: number;
    /// @default 1f32
    badSuffixProp?: number;
    /// @default	2.5
    tabSepProp?: number;
    /// @default "tab	value"
    tabInStrProp?: string;
    /** @default 3.5 */
    blockNumProp?: number;
    /// @defaultValue 9.9
    prefixTagProp?: boolean;
    /// @default
    bareTagProp?: boolean;
    /// @default 1e+2
    expPlusProp?: number;
    /// @default 00.5f64
    leadingZeroProp?: number;
    /// @default "a\u{41}b"
    unicodeBraceProp?: string;
    /// @default "a\x41b"
    hexEscapeProp?: string;
    /// @default "\uD83D\uDE00"
    surrogatePairProp?: string;
    /// @default "a\qb"
    unknownEscapeProp?: string;
    /// @default "y" */
    lineEndStarProp?: string;
    /// @default 00o17
    octalGarbageProp?: number;
    /// @default 0_0x10
    hexGarbageProp?: number;
    /// @default 00e2
    leadingZeroExpProp?: number;
}

export declare class CodeInjectionClass {
    "x-dash": string;
    normalProp: number;
}
