// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

package hle.tool

import std.ast.*
import std.collection.*
import std.regex.{Regex, RegexFlag}

// Identifier and package-name tables shared by the sanitizer helpers. Regex is immutable after construction
// and matches/replaceAll are read-only, so the static instances are safe to reuse across threads.
private struct CjNameTables {
    static let XID_START_REGEX = Regex("^\\p{XID_Start}", [RegexFlag.Unicode])
    static let NON_XID_CONTINUE_REGEX = Regex("[^\\p{XID_Continue}]", [RegexFlag.Unicode])
    // Contextual keywords accepted as identifiers in package declarations (ParserImpl::SkipKeyWordIdentifier).
    static let CONTEXTUAL_KEYWORDS: Array<String> = ["public", "private", "internal", "protected", "override",
        "redef", "abstract", "sealed", "open", "common", "specific", "features"]
    // Words that cannot be a package-name segment: the default-mode hard keywords (Tokens.inc, minus the
    // contextual keywords above), the '_' wildcard, and 'true'/'false' which lex as boolean literals. The
    // eh/local-mode-only words are plain identifiers by default (Lexer.cpp LookupKeyword) and stay accepted.
    static let RESERVED_PACKAGE_WORDS: Array<String> = ["as", "_", "Int8", "Int16", "Int32", "Int64", "IntNative",
        "UInt8", "UInt16", "UInt32", "UInt64", "UIntNative", "Float16", "Float32", "Float64", "Rune", "Bool",
        "Nothing", "Unit", "struct", "enum", "VArray", "This", "package", "import", "class", "interface", "func",
        "macro", "quote", "let", "var", "const", "type", "init", "this", "super", "if", "else", "case", "try",
        "catch", "finally", "for", "do", "while", "throw", "return", "continue", "break", "in", "is", "match",
        "where", "extend", "with", "prop", "static", "foreign", "inout", "mut", "unsafe", "operator", "spawn",
        "synchronized", "main", "true", "false"]
}

// Sanitize a name fragment that is embedded into a generated Cangjie identifier.
// Unicode XID_Continue characters are valid inside Cangjie identifiers and are
// preserved to keep existing generated type names stable. Any other character
// (for example '@', '.', spaces or braces from a .d.ts file name) is replaced
// with '_' so untrusted input can neither produce an invalid identifier nor
// inject code.
public func sanitizeIdentifierPart(name: String): String {
    let sanitized = CjNameTables.NON_XID_CONTINUE_REGEX.replaceAll(name, "_")
    if (sanitized.isEmpty()) {
        return "_"
    }
    sanitized
}

// Format a byte (<= 0xFF) as two lowercase hex digits.
private func byteHexDigits(u: UInt32): String {
    let digits = "0123456789abcdef"
    let hi = digits[Int64(u >> 4)]
    let lo = digits[Int64(u & 0x0F)]
    "${Rune(UInt32(hi)).toString()}${Rune(UInt32(lo)).toString()}"
}

// Convert arbitrary text into a Cangjie string literal, escaping characters that would otherwise terminate the
// literal or trigger string interpolation. Control characters (C0 range and DEL) are emitted with the compiler's
// legal escapes or \u{...} so no raw control byte reaches generated source. Used for untrusted values such as
// file-name-derived module names, class names and @default string contents.
public func toCangjieStringLiteral(value: String): String {
    let escaped = StringBuilder()
    // iterate the rune array: for-in over String yields UTF-8 bytes, not runes
    for (c in value.toRuneArray()) {
        match (UInt32(c)) {
            case 0x5C => escaped.append("\\\\") // backslash
            case 0x22 => escaped.append("\\\"") // double quote
            case 0x24 => escaped.append("\\$") // '$' would start interpolation
            case 0x0A => escaped.append("\\n")
            case 0x0D => escaped.append("\\r")
            case 0x09 => escaped.append("\\t")
            case 0x08 => escaped.append("\\b")
            case 0x0C => escaped.append("\\f")
            case 0x0B => escaped.append("\\v")
            case 0x00 => escaped.append("\\0")
            case _ =>
                let u = UInt32(c)
                if (u < 0x20 || u == 0x7F) {
                    escaped.append("\\u{${byteHexDigits(u)}}")
                } else {
                    escaped.append(c.toString())
                }
        }
    }
    "\"" + escaped.toString() + "\""
}

// Escape comment delimiters in untrusted content to prevent block-comment
// injection (e.g. a d.ts string literal containing "*/" would prematurely
// close an enclosing /* ... */ comment and leak code outside it).
public func escapeComment(s: String): String {
    s.replace("*/", "*\\/").replace("/*", "/\\*")
}

// Map raw untrusted text to a legal standalone Cangjie identifier: keep XID characters, replace the rest
// with '_', and prefix '_' when the first character would not be XID_Start. Unlike sanitizeIdentifierPart,
// this handles names used directly as identifiers rather than fragments behind a legal prefix.
public func toCJIdentifier(name: String): String {
    let cleaned = sanitizeIdentifierPart(name)
    if (cleaned.startsWith("_") || CjNameTables.XID_START_REGEX.matches(cleaned)) {
        return cleaned
    }
    "_" + cleaned
}

// Check a package name segment: a Cangjie identifier or a contextual keyword.
private func isCJPackageSegment(seg: String): Bool {
    if (seg.isEmpty()) {
        return false
    }
    if (seg != toCJIdentifier(seg)) {
        return false
    }
    if (CjNameTables.CONTEXTUAL_KEYWORDS.contains(seg)) {
        return true
    }
    !CjNameTables.RESERVED_PACKAGE_WORDS.contains(seg)
}

// Best-effort normalize arbitrary text (e.g. a directory or file name) into a legal Cangjie package name:
// split on '.', keep segments that are already legal package segments verbatim, and sanitize every other
// segment into a legal identifier, appending '_' when the result would be a reserved word or the bare '_'.
// Segments are blank-trimmed first so that directory names like 'lib .api' derive 'lib.api', matching the
// name cjc parses out of the historical 'package tpclib .api' output.
public func sanitizeCJPackageName(name: String): String {
    if (name.isEmpty()) {
        return name
    }
    let fixed = ArrayList<String>()
    for (seg in name.split(".")) {
        let trimmed = trimPackageBlanks(seg)
        if (isCJPackageSegment(trimmed)) {
            fixed.add(trimmed)
        } else {
            var sanitized = toCJIdentifier(trimmed)
            if (!isCJPackageSegment(sanitized)) {
                sanitized = "${sanitized}_"
            }
            fixed.add(sanitized)
        }
    }
    String.join(fixed.toArray(), delimiter: ".")
}

// Blank characters the Cangjie lexer skips between tokens (LexerImpl::Scan); '\v' is not skipped and must
// stay rejected in package names.
private func trimPackageBlanks(s: String): String {
    s.trimStart(" \t\f").trimEnd(" \t\f")
}

// Check a module name is a legal Cangjie package name per ParserImpl::ParsePackageHeader: an optional
// 'org::' prefix followed by dot-separated segments that are identifiers or contextual keywords. The
// 200-byte package-name length limit is left to cjc: it normalizes identifiers to NFC before applying
// that limit, so counting raw bytes here would wrongly reject NFD names cjc accepts.
public func isValidCJPackageName(name: String): Bool {
    var body = name
    if (let Some(i) <- name.indexOf("::")) {
        if (!isCJPackageSegment(trimPackageBlanks(name[..i]))) {
            return false
        }
        body = name[i + 2..]
        if (body.contains("::")) {
            return false
        }
    }
    for (seg in body.split(".")) {
        if (!isCJPackageSegment(trimPackageBlanks(seg))) {
            return false
        }
    }
    true
}

// Safely wrap raw d.ts comment text (which may include its own // or /* */
// delimiters) into a single escaped block comment, preventing injection
// from "*/" sequences inside the original comment content.
public func escapeRawComment(comment: String): String {
    "/* " + escapeComment(comment) + " */"
}

public func addComment(msg: String, reason!: ?String = None): Tokens {
    let safeMsg = escapeComment(msg)
    if (let Some(r) <- reason) {
        Tokens([Token(TokenKind.COMMENT, "// ${escapeComment(r)}"), nl, Token(TokenKind.COMMENT, "/*${safeMsg}*/"), nl])
    } else {
        Tokens([Token(TokenKind.COMMENT, "/*${safeMsg}*/"), nl])
    }
}

public func dedupFuncName(name: String): String {
    match (name) {
        case "init" | "getObject" | "generateJSO" => "_" + name //以防函数名为仓颉关键字或者重名，此处可扩展
        case _ => name
    }
}

public func dedupVarName(name: String): String {
    match (name) {
        case "type" | "extra" => "_" + name.replace("?", "") //以防函数名为仓颉关键字或者重名，此处可扩展
        case _ => name.replace("?", "")
    }
}

public func checkCangjieKeyword(name: String): String {
    if (cangjieKeyword.contains(name)) {
        "`${name}`"
    } else {
        name
    }
}

/**
 * @return Array & inner type
 */
public func isArray(typeStr: String): Bool {
    // Array<Byte> is JSInteropType, can use fromJSValue/toJSValue
    if (typeStr == "Array<Byte>" || typeStr == "Array<UInt8>") {
        return false
    }
    typeStr.startsWith("Array<") && typeStr.endsWith(">")
}

/**
 * @return BigInt
 */
public func isBigInt(typeStr: String): Bool {
    typeStr == "BigInt"
}

/**
 * @return Uint8Array
 */
public func isUint8Array(typeStr: String): Bool {
    typeStr == "Uint8Array"
}

/**
 * @return number[]
 */
public func isNumberArray(typeStr: String): Bool {
    typeStr == "number[]"
}

public func mergeCommentToken(arkComment: String, brief: String): Token {
    let safeBrief = escapeComment(brief)
    let sinceIdx = arkComment.indexOf("@since") ?? arkComment.size
    let subArkComment = arkComment[sinceIdx..]
    let nextCRLF = subArkComment.indexOf("\n") ?? 0

    var comment = "/**\n\t * " + "@brief ${safeBrief}" + "\n\t */"
    if (arkComment.contains("@since")) {
        comment = arkComment[..sinceIdx] + "@brief ${safeBrief}" + subArkComment[nextCRLF..]
    } else {
        if (arkComment.size != 0) {
            comment = comment + "\n\t" + arkComment
        }
    }
    comment = comment
        .replace("{ boolean }", "{ Bool }")
        .replace("{ string }", "{ String }")
        .replace("{ BusinessError }", "{ BusinessException }")
    Token(TokenKind.COMMENT, comment)
}

public func isAsyncCallback(typeStr: String): Bool {
    typeStr.startsWith("AsyncCallback<") && typeStr.endsWith(">")
}

public func transAsyncCallback(typeStr: String): String {
    "AsyncCallback<${typeStr}>"
}

public func funcRetPromiseOnly(methodType: MethodType): Bool {
    let parentMethods = methodType.namespace?.methods ?? methodType.obj?.methods ?? throw IllegalArgumentException(
        "method parent not found")
    for (method in parentMethods) {
        if (refEq(method, methodType)) {
            continue
        }
        if (method.name == methodType.name) {
            if (method.returns.contains(promise)) {
                continue
            }
            let paramSize = methodType.params.size
            if (method.params.size < paramSize) {
                continue
            }
            if (paramSize == 1) {
                continue
            }
            if (methodType.params == method.params[..paramSize]) {
                return false
            }
        }
    }
    return true
}

public func checkAPIAndCommentOut(token: Tokens, comment: String): Tokens {
    if (comment.contains("@systemapi")) {
        return addComment(token.toString(), reason: "this is systemapi")
    }
    if (comment.contains("@deprecated")) {
        return addComment(token.toString(), reason: "this api is deprecated")
    }
    token
}

public func removeTsSuffix(name: String): String {
    if (name.endsWith(".d.ts")) {
        name[..name.size - 5]
    } else if (name.endsWith(".d.ets")) {
        name[..name.size - 6]
    } else {
        name
    }
}

public func camelToUnderscore(name: String): String {
    var result = StringBuilder()
    let runes = name.toRuneArray()
    var index = 0
    for (c in runes) {
        if (c.isAsciiUpperCase()) {
            // Avoid appending extra '_', eg: Index.d.ts or X_Index.d.ts
            if (index != 0 && runes[index - 1] != r"_") {
                result.append("_")
            }
            result.append(c.toAsciiLowerCase().toString())
        } else {
            result.append(c.toString())
        }
        index += 1
    }
    result.toString()
}

public func max<T>(a: T, b: T, others: Array<T>): T where T <: Comparable<T> {
    var max = if (a > b) {
        a
    } else {
        b
    }
    if (others.size == 0) {
        return max
    }
    for (item in others) {
        if (item > max) {
            max = item
        }
    }
    return max
}

public func hasEventAPI(methods: ArrayList<MethodType>): Bool {
    for (m in methods) {
        if (isEventAPI(m)) {
            return true
        }
    }
    false
}

public func isEventAPI(method: MethodType): Bool {
    return (method.name == "on" || method.name == "off") && method.params.size >= 2 && !method.modifiers.contains("StaticKeyword");
}

public func declareCallbackManager(): Tokens {
    quote(let callbackManager = CallbackManager<String, JSValue>()) + nl + nl
}

public func getTokenWithoutNL(str: String): Tokens {
    let res = Tokens()
    return res.append(Token(TokenKind.COMMENT, str))
}

public func splitUnionParams(params: ArrayList<TsParameter>): Array<ArrayList<TsParameter>> {
    var result: Array<ArrayList<TsParameter>> = [params]
    for (i in 0..params.size) {
        let p = params[i]
        if (let TsUnion(types) <- p.ty) {
            // Do not split union type which pattern is "T|null" or "T|undefined" or "T|void"
            let nonNullTypes: ArrayList<TsType> = ArrayList<TsType>()
            for (e in types) {
                match (e) {
                    case TsNull | TsUndefined | TsVoid => ()
                    case _ => nonNullTypes.add(e)
                }
            }
            if (nonNullTypes.size == 1) {
                continue
            }
            result = result |>
                flatMap {
                r => types.map {
                    t => ArrayList(r.size, {
                        j => if (j == i) {
                            TsParameter(p.name, t, p.optional)
                        } else {
                            r[j]
                        }
                    })
                }
            } |> collectArray
        }
    }
    result
}

public func getTypeParametersToken(typeParameters: ArrayList<TypeParameter>): Tokens {
    let typeParametersToken = Tokens()
    if (typeParameters.isEmpty()) {
        return typeParametersToken
    }

    typeParametersToken.append(Token(TokenKind.LT))
    for (i in 0..typeParameters.size) {
        typeParametersToken.append(Token(TokenKind.IDENTIFIER, typeParameters[i].name))
        if (i < typeParameters.size - 1) {
            typeParametersToken.append(commaToken)
        }
    }
    typeParametersToken.append(Token(TokenKind.GT))
    return typeParametersToken
}

public func getTypeConstraintsToken(typeParameters: ArrayList<TypeParameter>): Tokens {
    let typeConstraintsToken = Tokens()
    if (typeParameters.size == 0) {
        return typeConstraintsToken
    } else {
        var name = "where "
        for (i in 0..typeParameters.size) {
            name += "${typeParameters[i].name} <: JSInteropType<${typeParameters[i].name}>"
            name += if (i != typeParameters.size - 1) {
                ", "
            } else {
                ""
            }
        }
        return Token(TokenKind.IDENTIFIER, name).toTokens()
    }
}
