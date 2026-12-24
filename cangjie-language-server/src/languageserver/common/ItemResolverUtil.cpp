// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <string>
#include "cangjie/AST/Node.h"
#include "cangjie/AST/Types.h"
#include "cangjie/Basic/Match.h"
#include "../logger/Logger.h"
#include "Utils.h"
#include "cangjie/Utils/CastingTemplate.h"
#include "ItemResolverUtil.h"

using namespace Cangjie;
using namespace Cangjie::AST;

namespace {
bool CheckSourceType(Ptr<Cangjie::AST::Type> type)
{
    if (!type) {
        return false;
    }
    std::unordered_set<ASTKind> sourceTypes = {ASTKind::TUPLE_TYPE};
    return sourceTypes.find(type->astKind) != sourceTypes.end();
}

bool StartsWith(const std::string& str, const std::string prefix)
{
    return (str.rfind(prefix, 0) == 0);
}

std::string EscapeSnippetText(const std::string &text)
{
    std::string escaped;
    escaped.reserve(text.size());
    for (char ch : text) {
        // Escape source text only; the surrounding snippet placeholders remain active.
        if (ch == '$' || ch == '}' || ch == '\\') {
            escaped += '\\';
        }
        escaped += ch;
    }
    return escaped;
}

void AppendLambdaReturnTypeInsert(std::string &insertText, Ptr<Cangjie::AST::Type> retType, int numParm,
    const std::string &filePath, Cangjie::SourceManager *sourceManager)
{
    if (!retType || ark::ItemResolverUtil::FetchTypeString(*retType).empty()) {
        return;
    }
    insertText += "${" + std::to_string(numParm) + ":";
    std::string returnType;
    ark::ItemResolverUtil::DealTypeDetail(returnType, retType, filePath, sourceManager);
    insertText += EscapeSnippetText(returnType);
    insertText += "}";
}
} // namespace

namespace ark {
std::unordered_map<std::string, int> InitKeyMap()
{
    std::unordered_map<std::string, int> keyMap = {};
    for (auto &i: TOKENS) {
        if (IsExperimental(i)) {
            continue;
        }
        std::string token(i);
        if (token.empty() || !isalpha(token[0])) { continue; }
        keyMap[token] = 1;
    }
    return keyMap;
}

const std::unordered_map<std::string, int> keyMap = InitKeyMap();
const int ATTRIBUTE_MACRO_PARAM_NUM = MACRO_ATTR_ARGS;
const int ATTRIBUTE_MACRO_PARAM_POSITION = 0;

std::string ItemResolverUtil::ResolveNameByNode(Cangjie::AST::Node &node)
{
    if (ark::Is<MacroExpandDecl>(&node)) {
        auto decl = dynamic_cast<MacroExpandDecl *>(&node);
        if (decl->invocation.decl != nullptr) {
            return ResolveNameByNode(*decl->invocation.decl);
        }
        return "";
    } else if (ark::Is<Decl>(&node)) {
        auto decl = dynamic_cast<Decl *>(&node);
        return decl->identifier;
    } else if (ark::Is<Package>(&node)) {
        auto pkg = dynamic_cast<Package *>(&node);
        return pkg->fullPackageName;
    } else {
        return "";
    }
}

CompletionItemKind ItemResolverUtil::ResolveKindByNode(Cangjie::AST::Node &node)
{
    return Meta::match(node)(
        [](const Cangjie::AST::VarDecl & /* decl */) {
            return CompletionItemKind::CIK_VARIABLE;
        },
        [](const Cangjie::AST::FuncDecl &decl) {
            if (decl.TestAttr(Cangjie::AST::Attribute::CONSTRUCTOR)) {
                return CompletionItemKind::CIK_CONSTRUCTOR;
            }
            return CompletionItemKind::CIK_METHOD;
        },
        [](const Cangjie::AST::MacroDecl & /* decl */) {
            return CompletionItemKind::CIK_METHOD;
        },
        [](Cangjie::AST::ClassDecl & /* decl */) {
            return CompletionItemKind::CIK_CLASS;
        },
        [](Cangjie::AST::InterfaceDecl & /* decl */) {
            return ark::CompletionItemKind::CIK_INTERFACE;
        },
        [](Cangjie::AST::EnumDecl & /* decl */) {
            return CompletionItemKind::CIK_ENUM;
        },
        [](Cangjie::AST::GenericParamDecl & /* decl */) {
            return CompletionItemKind::CIK_VARIABLE;
        },
        [](Cangjie::AST::StructDecl & /* decl */) {
            return CompletionItemKind::CIK_STRUCT;
        },
        [](Cangjie::AST::TypeAliasDecl & /* decl */) {
            return CompletionItemKind::CIK_CLASS;
        },
        [](Cangjie::AST::BuiltInDecl & /* decl */) {
            return CompletionItemKind::CIK_CLASS;
        },
        [](Cangjie::AST::PrimaryCtorDecl & /* decl */) {
            return CompletionItemKind::CIK_METHOD;
        },
        [](Cangjie::AST::VarWithPatternDecl & /* decl */) {
            return CompletionItemKind::CIK_VARIABLE;
        },
        [](const Cangjie::AST::MacroExpandDecl &decl) {
            if (!decl.invocation.decl) { return CompletionItemKind::CIK_MISSING; }
            return ResolveKindByNode(*decl.invocation.decl);
        },
        // ----------- Match nothing --------------------
        []() {
            return CompletionItemKind::CIK_MISSING;
        });
}

CompletionItemKind ItemResolverUtil::ResolveKindByASTKind(Cangjie::AST::ASTKind &astKind)
{
    switch (astKind) {
        case Cangjie::AST::ASTKind::VAR_DECL:
            return CompletionItemKind::CIK_VARIABLE;
        case Cangjie::AST::ASTKind::FUNC_DECL:
            return CompletionItemKind::CIK_METHOD;
        case Cangjie::AST::ASTKind::MACRO_DECL:
            return CompletionItemKind::CIK_METHOD;
        case Cangjie::AST::ASTKind::CLASS_DECL:
            return CompletionItemKind::CIK_CLASS;
        case Cangjie::AST::ASTKind::INTERFACE_DECL:
            return ark::CompletionItemKind::CIK_INTERFACE;
        case Cangjie::AST::ASTKind::ENUM_DECL:
            return CompletionItemKind::CIK_ENUM;
        case Cangjie::AST::ASTKind::GENERIC_PARAM_DECL:
            return CompletionItemKind::CIK_VARIABLE;
        case Cangjie::AST::ASTKind::STRUCT_DECL:
            return CompletionItemKind::CIK_STRUCT;
        case Cangjie::AST::ASTKind::TYPE_ALIAS_DECL:
            return CompletionItemKind::CIK_CLASS;
        case Cangjie::AST::ASTKind::BUILTIN_DECL:
            return CompletionItemKind::CIK_CLASS;
        case Cangjie::AST::ASTKind::PRIMARY_CTOR_DECL:
            return CompletionItemKind::CIK_METHOD;
        case Cangjie::AST::ASTKind::VAR_WITH_PATTERN_DECL:
            return CompletionItemKind::CIK_VARIABLE;
        case Cangjie::AST::ASTKind::MACRO_EXPAND_DECL:
            return CompletionItemKind::CIK_METHOD;
        case Cangjie::AST::ASTKind::THIS_PARAM:
        default:
            return CompletionItemKind::CIK_MISSING;
    }
}

std::string ItemResolverUtil::ResolveDetailByNode(Cangjie::AST::Node &node, SourceManager *sourceManager)
{
    std::string detail;
    return Meta::match(node)(
        [&detail, sourceManager](const Cangjie::AST::VarDecl &decl) {
            ResolveVarDeclDetail(detail, decl, sourceManager);
            return detail;
        },
        [&detail, sourceManager](const Cangjie::AST::FuncDecl &decl) {
            ResolveFuncDeclDetail(detail, decl, sourceManager);
            return detail;
        },
        [&detail, sourceManager](const Cangjie::AST::MacroDecl &decl) {
            ResolveMacroDeclDetail(detail, decl, sourceManager);
            return detail;
        },
        [&detail, sourceManager](Cangjie::AST::ClassDecl &decl) {
            ResolveClassDeclDetail(detail, decl, sourceManager);
            return detail;
        },
        [&detail, sourceManager](Cangjie::AST::InterfaceDecl &decl) {
            ResolveInterfaceDeclDetail(detail, decl, sourceManager);
            return detail;
        },
        [&detail, sourceManager](const Cangjie::AST::EnumDecl &decl) {
            ResolveEnumDeclDetail(detail, decl, sourceManager);
            return detail;
        },
        [&detail](const Cangjie::AST::StructDecl &decl) {
            ResolveStructDeclDetail(detail, decl);
            return detail;
        },
        [&detail](const Cangjie::AST::GenericParamDecl &decl) {
            ResolveGenericParamDeclDetail(detail, decl);
            return detail;
        },
        [&detail, sourceManager](const Cangjie::AST::TypeAliasDecl &decl) {
            ResolveTypeAliasDetail(detail, decl, sourceManager);
            return detail;
        },
        [&detail](const Cangjie::AST::BuiltInDecl &decl) {
            ResolveBuiltInDeclDetail(detail, decl);
            return detail;
        },
        [&detail, sourceManager](const Cangjie::AST::PrimaryCtorDecl &decl) {
            ResolvePrimaryCtorDeclDetail(detail, decl, sourceManager);
            return detail;
        },
        [&detail, sourceManager](const Cangjie::AST::VarWithPatternDecl &decl) {
            ResolvePatternDetail(detail, decl.irrefutablePattern.get(), sourceManager);
            return detail;
        },
        [&detail, sourceManager](const Cangjie::AST::MacroExpandDecl &decl) {
            if (!decl.invocation.decl) { return detail; }
            detail = ResolveDetailByNode(*decl.invocation.decl, sourceManager);
            return detail;
        },
        [&detail, sourceManager](const Cangjie::AST::ExtendDecl &decl) {
            ResolveExtendDeclDetail(detail, decl, sourceManager);
            return detail;
        },
        // ----------- Match nothing --------------------
        [&detail]() { return detail; });
}

std::string ItemResolverUtil::ResolveSignatureByNode(const Node &node, Cangjie::SourceManager *sourceManager,
                                                     bool isCompletionInsert, bool isAfterAT)
{
    std::string signature;
    return Meta::match(node)(
        [&signature](const Cangjie::AST::VarDecl &decl) {
            if (decl.TestAttr(Attribute::ENUM_CONSTRUCTOR) && decl.outerDecl) {
                return signature + decl.outerDecl->identifier + GetGenericParamByDecl(decl.outerDecl->GetGeneric()) +
                       CONSTANTS::DOT() + decl.identifier;
            }
            return signature + decl.identifier;
        },
        [&signature, sourceManager, isCompletionInsert, isAfterAT](const Cangjie::AST::FuncDecl &decl) {
            ResolveFuncDeclSignature(signature, decl, sourceManager, isCompletionInsert, isAfterAT);
            // case: sth...0(), doesn't need to be shown
            return decl.TestAttr(Cangjie::AST::Attribute::HAS_INITIAL) ? "" : signature;
        },
        [&signature](const Cangjie::AST::MainDecl &decl) {
            signature += decl.identifier + "()";
            return signature;
        },
        [&signature, sourceManager](const Cangjie::AST::MacroDecl &decl) {
            ResolveMacroDeclSignature(signature, decl, sourceManager);
            return decl.TestAttr(Cangjie::AST::Attribute::HAS_INITIAL) ? "" : signature;
        },
        [&signature](const Cangjie::AST::ClassDecl &classDecl) {
            return signature + classDecl.identifier + GetGenericParamByDecl(classDecl.generic.get());
        },
        [&signature](const Cangjie::AST::InterfaceDecl &interfaceDecl) {
            return signature + interfaceDecl.identifier + GetGenericParamByDecl(interfaceDecl.generic.get());
        },
        [&signature](const Cangjie::AST::EnumDecl &enumDecl) {
            return signature + enumDecl.identifier  + GetGenericParamByDecl(enumDecl.generic.get());
        },
        [&signature](const Cangjie::AST::GenericParamDecl &genericParamDecl) {
            return signature + genericParamDecl.identifier;
        },
        [&signature](const Cangjie::AST::StructDecl &structDecl) {
            return signature + structDecl.identifier + GetGenericParamByDecl(structDecl.generic.get());
        },
        [&signature](const Cangjie::AST::Package &decl) {
            return signature + decl.fullPackageName;
        },
        [&signature](const Cangjie::AST::TypeAliasDecl &decl) {
            return signature + decl.identifier + GetGenericParamByDecl(decl.generic.get());
        },
        [&signature](const Cangjie::AST::BuiltInDecl &decl) {
            return signature + decl.identifier + GetGenericParamByDecl(decl.generic.get());
        },
        [&signature, sourceManager, isCompletionInsert, isAfterAT](const Cangjie::AST::MacroExpandDecl &decl) {
            if (!decl.invocation.decl) { return signature; }
            signature = ResolveSignatureByNode(*decl.invocation.decl, sourceManager, isCompletionInsert, isAfterAT);
            return signature;
        },
        [&signature, sourceManager](const Cangjie::AST::VarWithPatternDecl &decl) {
            ResolvePatternSignature(signature, decl.irrefutablePattern.get(), sourceManager);
            return signature;
        },
        [&signature, sourceManager, isAfterAT](const Cangjie::AST::PrimaryCtorDecl &decl) {
            ResolvePrimaryCtorDeclSignature(signature, decl, sourceManager, isAfterAT);
            return signature;
        },
        // ----------- Match nothing --------------------
        [&signature]() {
            return signature;
        });
}

std::string ItemResolverUtil::ResolveSourceByNode(Ptr<Cangjie::AST::Decl> decl, std::string path)
{
    if (!decl) {
        return "";
    }
    std::string source = "Declared in: ";

    if (decl->curFile) {
        std::string fileName = decl->curFile->fileName;
        std::string realPath = path;

        if (IsCommonSpecificSymbol(decl)) {
            realPath = GetRealFilePathInCommonSpecific(decl);
            fileName = FileUtil::GetFileName(realPath);
        }

#ifdef _WIN32
        std::optional<std::string> fileNameOpt =
            Cangjie::StringConvertor::NormalizeStringToUTF8(fileName);
        if (fileNameOpt.has_value()) {
            fileName = fileNameOpt.value();
        }
        GetRealFileName(fileName, realPath);
#endif
        source += fileName;
    }

    source += CONSTANTS::BLANK();
    source += "Package info: ";
    source += decl->fullPackageName;

    return source;
}

std::string ItemResolverUtil::GetGenericParamByDecl(Ptr<Cangjie::AST::Generic> genericDecl)
{
    if (genericDecl == nullptr) { return ""; }
    std::string genericString = "<";
    bool first = true;
    for (auto &it:genericDecl->typeParameters) {
        if (!first) { genericString += ", "; }
        genericString += it->identifier;
        first = false;
    }
    genericString += ">";
    return genericString;
}

int ItemResolverUtil::AddGenericInsertByDecl(std::string &detail, Ptr<Cangjie::AST::Generic> genericDecl)
{
    int numParm = 0;
    if (genericDecl == nullptr) { return numParm; }
    // if Generic-T only one let it be the last one $0 because $0 can use code completion
    numParm = 1;
    detail += "<";
    bool first = true;
    for (auto &it:genericDecl->typeParameters) {
        if (!first) { detail += ", "; }
        detail += "${" + std::to_string(numParm) + ":" + it->identifier + "}";
        numParm++;
        first = false;
    }
    detail += ">";
    return numParm;
}

std::string ItemResolverUtil::GetGenericInsertByDecl(Ptr<Cangjie::AST::Generic> genericDecl)
{
    if (genericDecl == nullptr) { return ""; }
    std::string genericInsert = "<";
    bool first = true;
    // if Generic-T only one let it be the last one $0 because $0 can use code completion
    int numParm = 1;
    for (auto &it : genericDecl->typeParameters) {
        if (!it) { continue; }
        if (!first) { genericInsert += ", "; }
        genericInsert += "${" + std::to_string(numParm) + ":" + it->identifier + "}";
        numParm++;
        first = false;
    }
    genericInsert += ">";
    return genericInsert;
}

Ptr<Decl> ItemResolverUtil::GetDeclByTy(Cangjie::AST::Ty *ty)
{
    Ptr<Decl> decl = nullptr;
    if (ty == nullptr) { return nullptr; }
    return Meta::match(*ty)(
        [&](const ClassTy &classTy) {
            Ptr<Decl> decl = classTy.decl;
            return decl;
        },
        [&](const InterfaceTy &interfaceTy) {
            Ptr<Decl> decl = interfaceTy.decl;
            return decl;
        },
        [&](const StructTy &structTy) {
            Ptr<Decl> decl = structTy.decl;
            return decl;
        },
        [&](const EnumTy &enumTy) {
            Ptr<Decl> decl = enumTy.decl;
            return decl;
        },
        [&]() {
            return decl;
        });
}

std::string ItemResolverUtil::ResolveInsertByNode(const Cangjie::AST::Node &node, Cangjie::SourceManager *sourceManager,
                                                  bool isAfterAT)
{
    std::string signature;
    return Meta::match(node)(
        [&signature](const Cangjie::AST::VarDecl &varDecl) {
            return signature + varDecl.identifier;
        },
        [&signature, sourceManager, isAfterAT](const Cangjie::AST::FuncDecl &funcDecl) {
            ResolveFuncLikeDeclInsert(signature, funcDecl, sourceManager, isAfterAT);
            // case: sth...0(), doesn't need to be shown
            return funcDecl.TestAttr(Cangjie::AST::Attribute::HAS_INITIAL) ? "" : signature;
        },
        [&signature, sourceManager, isAfterAT](const Cangjie::AST::PrimaryCtorDecl &primaryCtorDecl) {
            ResolveFuncLikeDeclInsert(signature, primaryCtorDecl, sourceManager, isAfterAT);
            return signature;
        },
        [&signature, sourceManager](const Cangjie::AST::MacroDecl &macroDecl) {
            if (macroDecl.desugarDecl && macroDecl.desugarDecl->funcBody) {
                ResolveFuncLikeDeclInsert(signature, *macroDecl.desugarDecl.get(), sourceManager);
            }
            return signature.empty() ? macroDecl.identifier : signature;
        },
        [&signature](const Cangjie::AST::ClassDecl &classDecl) {
            return signature + classDecl.identifier + GetGenericInsertByDecl(classDecl.GetGeneric());
        },
        [&signature](const Cangjie::AST::InterfaceDecl &interfaceDecl) {
            return signature + interfaceDecl.identifier + GetGenericInsertByDecl(interfaceDecl.GetGeneric());
        },
        [&signature](const Cangjie::AST::EnumDecl &enumDecl) {
            return signature + enumDecl.identifier + GetGenericInsertByDecl(enumDecl.GetGeneric());
        },
        [&signature](const Cangjie::AST::GenericParamDecl &genericParamDecl) {
            return signature + genericParamDecl.identifier;
        },
        [&signature](const Cangjie::AST::StructDecl &structDecl) {
            return signature + structDecl.identifier + GetGenericInsertByDecl(structDecl.GetGeneric());
        },
        [&signature](const Cangjie::AST::Package &packageDecl) {
            return signature + packageDecl.fullPackageName;
        },
        [&signature](const Cangjie::AST::TypeAliasDecl &typeAliasDecl) {
            return signature + typeAliasDecl.identifier + GetGenericInsertByDecl(typeAliasDecl.GetGeneric());
        },
        [&signature](const Cangjie::AST::BuiltInDecl &builtInDecl) {
            return signature + builtInDecl.identifier + GetGenericInsertByDecl(builtInDecl.GetGeneric());
        },
        [&signature, sourceManager, isAfterAT](const Cangjie::AST::MacroExpandDecl &decl) {
            if (!decl.invocation.decl) { return signature; }
            signature = ResolveInsertByNode(*decl.invocation.decl, sourceManager, isAfterAT);
            return signature;
        },
        // ----------- Match nothing --------------------
        [&signature]() {
            return signature;
        });
}

std::string ItemResolverUtil::FetchTypeString(const Cangjie::AST::Type &type)
{
    if (type.GetTy() == nullptr) {
        return "";
    }

    std::string identifier;
    return Meta::match(*(type.GetTy()))(
        [](const ClassTy &ty) {
            return GetString(ty);
        },
        [](const InterfaceTy &ty) {
            return GetGenericString(ty);
        },
        [](const EnumTy &ty) {
            return GetString(ty);
        },
        [](const StructTy &ty) {
            return GetString(ty);
        },
        [](const TypeAliasTy &ty) {
            return ty.declPtr->identifier.Val();
        },
        [](const GenericsTy &ty) {
            return ty.decl->identifier.Val();
        },
        [](const Ty &ty) {
            return ty.String();
        },
        [identifier]() {
            return identifier;
        });
}

template <typename T>
std::string ItemResolverUtil::GetGenericString(const T &t)
{
    if (!t.decl) {
        return {};
    }
    std::string typeStr = t.decl->identifier;
    if (!t.decl->generic) {
        return typeStr;
    }
    bool first = true;
    for (const auto &parameter : t.decl->generic->typeParameters) {
        if (!parameter) {
            continue;
        }
        typeStr += first ? "<" : ",";
        typeStr += parameter->identifier;
        first = false;
    }
    if (!first) {
        typeStr += ">";
    }
    return typeStr;
}

std::string GetModifierByNode(const Cangjie::AST::Node &node)
{
    std::string modifier;
    if (node.TestAttr(Attribute::PUBLIC)) {
        modifier += "public ";
    } else if (node.TestAttr(Attribute::PRIVATE)) {
        modifier += "private ";
    } else if (node.TestAttr(Attribute::INTERNAL)) {
        modifier += "internal ";
    } else if (node.TestAttr(Attribute::PROTECTED)) {
        modifier += "protected ";
    }

    if (node.TestAttr(Attribute::SEALED)) {
        modifier += "sealed ";
    }

    if (node.TestAttr(Attribute::STATIC)) {
        modifier += "static ";
    }

    if (node.TestAttr(Attribute::UNSAFE)) {
        modifier += "unsafe ";
    }

    if (node.TestAttr(Attribute::MUT)) {
        modifier += "mut ";
    }

    // spec: 'open' cannot modify 'abstract class'
    if (node.TestAttr(Attribute::ABSTRACT)) {
        modifier += "abstract ";
    } else if (node.TestAttr(Attribute::OPEN)) {
        modifier += "open ";
    }
    return modifier;
}

void ItemResolverUtil::AddTypeByNodeAndType(std::string &detail, const std::string filePath,
    Ptr<Cangjie::AST::Node> type, Cangjie::SourceManager *sourceManager)
{
    if (type == nullptr) { return; }
    std::string result;
    if (!filePath.empty() && sourceManager) {
        auto fileId = sourceManager->TryGetFileID(filePath);
        if (fileId) {
            result = sourceManager->GetContentBetween(fileId.value_or(0),
                                                      {type->GetBegin().line, type->GetBegin().column},
                                                      {type->GetEnd().line, type->GetEnd().column});
        }
    }
    if (result.empty()) {
        if (auto *asType = dynamic_cast<const Cangjie::AST::Type *>(type.get())) {
            result = ResolveTypeSignature(*asType);
        } else {
            result = type->ToString();
        }
        Utils::TrimString(result);
    }
    detail += result;
}

void ItemResolverUtil::ResolveVarDeclDetail(std::string &detail, const Cangjie::AST::VarDecl &decl,
                                            SourceManager *sourceManager)
{
    if (decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR)) {
        detail = ResolveSignatureByNode(decl);
        return;
    }
    detail = GetModifierByNode(decl);
    if (decl.isConst) {
        detail += "const ";
    } else if (decl.isVar) {
        detail += "var ";
    } else {
        detail += "let ";
    }
    // append identifier
    detail += ResolveSignatureByNode(decl);
    if (decl.type && !Ty::IsInitialTy(decl.type->aliasTy)) {
        detail += ": ";
        DealAliasType(decl.type, detail);
        GetInitializerInfo(detail, decl, sourceManager, true);
        return;
    }
    if (decl.GetTy() != nullptr && decl.GetTy()->kind == TypeKind::TYPE_FUNC) {
        if (decl.type) {
            detail += ": ";
            detail += ResolveTypeSignature(*decl.type);
        } else {
            GetDetailByTy(decl.GetTy().get(), detail);
        }
        return;
    }
    if (decl.GetTy() == nullptr) {
        return;
    }

    // for parse info
    if (GetString(*decl.GetTy()) == "UnknownType") {
        GetInitializerInfo(detail, decl, sourceManager, false);
        return;
    }
    std::string type{};
    if (decl.type) {
        type = ResolveTypeSignature(*decl.type);
    }
    if (type.empty()) {
        type = GetString(*decl.GetTy());
    }
    bool hasType = false;
    if (!type.empty()) {
        detail += ": ";
        detail += type;
        hasType = true;
    }
    GetInitializerInfo(detail, decl, sourceManager, hasType);
}

void ItemResolverUtil::GetInitializerInfo(std::string &detail, const Cangjie::AST::VarDecl &decl,
                                          SourceManager *sourceManager, bool hasType)
{
    if (decl.type != nullptr && decl.curFile != nullptr && !hasType) {
        detail += ": ";
        AddTypeByNodeAndType(detail, decl.curFile->filePath, decl.type.get(), sourceManager);
    }
    if (decl.initializer != nullptr && decl.curFile != nullptr) {
        detail += " = ";

        AddTypeByNodeAndType(detail, decl.curFile->filePath, decl.initializer.get(), sourceManager);
    }
    if (detail.length() > detailMaxLen) {
        detail = detail.substr(0, detailMaxLen);
        detail += "...";
    }
}

void ItemResolverUtil::GetDetailByTy(const Ty *ty, std::string &detail, bool isLambda)
{
    detail += "(";
    auto *ft = dynamic_cast<const FuncTy*>(ty);
    if (ft == nullptr) { return; }
    bool firstParams = true;
    for (auto &param : ft->paramTys) {
        if (!firstParams) {
            detail += ", ";
        }
        if (param != nullptr) {
            detail += GetString(*param);
        }
        firstParams = false;
    }
    detail += ")";
    if (ft->retTy != nullptr) {
        detail += isLambda ? "->" : ":";
        detail += ft->retTy->String();
    }
}

void ItemResolverUtil::ResolveFuncDeclQuickLook(std::string &quickLook, const Cangjie::AST::FuncDecl &decl,
                                                Cangjie::SourceManager *sourceManager)
{
    ResolveFuncDeclSignature(quickLook, decl, sourceManager);
    // Enhancing null-pointer judgment in release version
    if (decl.funcBody == nullptr || decl.funcBody->retType == nullptr || decl.identifier == "init") {
        return;
    }
    // append return type
    if (!FetchTypeString(*decl.funcBody->retType).empty() &&
        !decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR)
        && decl.funcBody->retType != nullptr) {
        std::string myFilePath = "";
        if (decl.outerDecl != nullptr &&
            decl.outerDecl->curFile != nullptr) { myFilePath = decl.outerDecl->curFile->filePath; }
        if (decl.curFile != nullptr) { myFilePath = decl.curFile->filePath; }
        if (myFilePath.empty()) { return; }
        quickLook += ": ";
        DealTypeDetail(quickLook, decl.funcBody->retType.get(), myFilePath, sourceManager);
    }
}

void ItemResolverUtil::ResolveMacroDeclDetail(std::string &detail, const Cangjie::AST::MacroDecl &decl,
                                              Cangjie::SourceManager *sourceManager)
{
    if (decl.desugarDecl == nullptr) {
        return;
    }
    detail = GetModifierByNode(decl);
    detail += "macro ";
    ResolveFuncDeclQuickLook(detail, *decl.desugarDecl.get(), sourceManager);
}

void ItemResolverUtil::ResolveFuncDeclDetail(std::string &detail, const Cangjie::AST::FuncDecl &decl,
                                             Cangjie::SourceManager *sourceManager)
{
    if (decl.TestAttr(Cangjie::AST::Attribute::MACRO_FUNC)) {
        detail = GetModifierByNode(decl);
        detail += "macro ";
        ResolveFuncDeclQuickLook(detail, decl, sourceManager);
    } else if (decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR)) {
        ResolveFuncDeclQuickLook(detail, decl, sourceManager);
    } else {
        detail += GetModifierByNode(decl);
        if (decl.propDecl) {
            detail += "prop ";
        } else {
            detail += "func ";
        }
        ResolveFuncDeclQuickLook(detail, decl, sourceManager);
        if (decl.propDecl) {
            std::string propIdentifier = decl.propDecl->identifier;
            std::string desugar = "$" + propIdentifier;
            size_t pos = detail.find(desugar);
            if (detail.find(desugar) == std::string::npos) {
                return;
            }
            detail.replace(pos, desugar.size(), propIdentifier + ".");
        }
    }
}

void ItemResolverUtil::ResolvePrimaryCtorDeclDetail(std::string &detail, const Cangjie::AST::PrimaryCtorDecl &decl,
                                                    Cangjie::SourceManager *sourceManager)
{
    detail = GetModifierByNode(decl);
    detail += "func ";
    ResolvePrimaryCtorDeclSignature(detail, decl, sourceManager);

    if (decl.funcBody == nullptr || decl.funcBody->retType == nullptr) { return; }
    // append return type
    if (!FetchTypeString(*decl.funcBody->retType).empty() &&
        !decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR) && decl.funcBody->retType != nullptr) {
        std::string myFilePath = "";
        if (decl.outerDecl != nullptr &&
            decl.outerDecl->curFile != nullptr) { myFilePath = decl.outerDecl->curFile->filePath; }
        if (decl.curFile != nullptr) { myFilePath = decl.curFile->filePath; }
        if (myFilePath.empty()) { return; }
        detail += ": ";
        DealTypeDetail(detail, decl.funcBody->retType.get(), myFilePath, sourceManager);
    }
}

void ItemResolverUtil::ResolvePrimaryCtorDeclSignature(std::string &detail,
                                                       const Cangjie::AST::PrimaryCtorDecl &decl,
                                                       Cangjie::SourceManager *sourceManager, bool isAfterAT)
{
    std::string myFilePath = "";
    if (decl.outerDecl != nullptr &&
        decl.outerDecl->curFile != nullptr) { myFilePath = decl.outerDecl->curFile->filePath; }
    if (decl.curFile != nullptr) { myFilePath = decl.curFile->filePath; }
    if (decl.funcBody == nullptr) { return; }
    detail += decl.identifier;
    if (decl.funcBody != nullptr && decl.funcBody->generic != nullptr &&
        !decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR)) {
        detail += GetGenericParamByDecl(decl.funcBody->generic.get());
    }
    bool isCustomAnnotationFlag = IsCustomAnnotation(decl);
    if (isAfterAT && isCustomAnnotationFlag) {
        detail += "[";
    } else {
        detail += "(";
    }
    ResolveFuncParamsContext ctx{sourceManager, myFilePath, true};
    ResolveFuncParams(detail, decl.funcBody->paramLists,
                      decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR), ctx);
    if (isAfterAT && isCustomAnnotationFlag) {
        detail += "]";
    } else {
        detail += ")";
    }
}
// LCOV_EXCL_START
void ItemResolverUtil::ResolvePatternSignature(std::string &signature, Ptr<Cangjie::AST::Pattern> pattern,
                                               Cangjie::SourceManager *sourceManager)
{
    if (!pattern) { return; }
    if (pattern->astKind == ASTKind::ENUM_PATTERN) {
        auto pEnumPattern = dynamic_cast<EnumPattern*>(pattern.get());
        if (!pEnumPattern) { return; }
        for (auto &ptn : pEnumPattern->patterns) {
            ResolvePatternSignature(signature, ptn.get(), sourceManager);
        }
        return;
    }
    if (pattern->astKind == ASTKind::VAR_PATTERN) {
        auto pVarPattern = dynamic_cast<VarPattern*>(pattern.get());
        if (!pVarPattern || !pVarPattern->varDecl) { return; }
        signature = pVarPattern->varDecl->identifier;
    }
}

void ItemResolverUtil::ResolvePatternDetail(std::string &detail, Ptr<Cangjie::AST::Pattern> pattern,
                                            Cangjie::SourceManager *sourceManager)
{
    if (!pattern) { return; }
    if (pattern->astKind == ASTKind::ENUM_PATTERN) {
        auto pEnumPattern = dynamic_cast<EnumPattern*>(pattern.get());
        if (!pEnumPattern) { return; }
        for (auto &ptn : pEnumPattern->patterns) {
            ResolvePatternDetail(detail, ptn.get(), sourceManager);
        }
        return;
    }
    if (pattern->astKind == ASTKind::VAR_PATTERN) {
        auto pVarPattern = dynamic_cast<VarPattern*>(pattern.get());
        if (!pVarPattern || !pVarPattern->varDecl) { return; }
        ResolveVarDeclDetail(detail, *pVarPattern->varDecl.get(), sourceManager);
    }
}
void ItemResolverUtil::ProcessSingleParam(std::string &detail,
                                          const OwnedPtr<Cangjie::AST::FuncParam> &param,
                                          bool isEnumConstruct,
                                          Cangjie::SourceManager *sourceManager,
                                          const std::string &filePath)
{
    if (param == nullptr) {
        return;
    }
    std::string paramName = param->identifier.GetRawText();
    if (keyMap.find(paramName) != keyMap.end()) {
        paramName = "`" + paramName + "`";
    }
    if ((param->TestAttr(Cangjie::AST::Attribute::COMPILER_ADD) &&
            paramName == "macroCallPtr")) { return; }

    if (!paramName.empty() && !isEnumConstruct) {
        detail += paramName;
        detail += param->isNamedParam ? "!: " : ": ";
    }
    if (param->GetTy() == nullptr) {
        return;
    }
    std::string tyName{};
    if (param->type) {
        tyName = ItemResolverUtil::ResolveTypeSignature(*param->type);
    }
    if (tyName.empty()) {
        tyName = GetString(*param->GetTy());
    }
    bool getTypeByNodeAndType = param->type != nullptr &&
                                (tyName == "UnknownType" ||
                                    (sourceManager && param->type->astKind == Cangjie::AST::ASTKind::FUNC_TYPE));
    if (param->type && !Ty::IsInitialTy(param->type->aliasTy)) {
        DealAliasType(param->type.get(), detail);
    } else if (getTypeByNodeAndType) {
        std::string typeName{};
        AddTypeByNodeAndType(typeName, filePath, param->type.get(), sourceManager);
        detail += typeName.empty() ? tyName : typeName;
    } else {
        detail += tyName;
    }
    GetFuncNamedParam(detail, sourceManager, filePath, param);
}

// LCOV_EXCL_STOP
void ItemResolverUtil::ResolveFuncParams(std::string &detail,
                                         const std::vector<OwnedPtr<FuncParamList>> &paramLists,
                                         bool isEnumConstruct,
                                         const ResolveFuncParamsContext &ctx)
{
    Cangjie::SourceManager *sourceManager = ctx.sourceManager;
    const std::string &filePath = ctx.filePath;
    bool needLastParam = ctx.needLastParam;
    if (paramLists.empty()) {
        return;
    }
    // no Curring, so just the first paramLists
    auto &paramList = paramLists.front();
    size_t paramCount = paramList->params.size();
    if (!needLastParam && paramCount > 0) {
        paramCount--;
    }

    for (size_t i = 0; i < paramCount; i++) {
        if (i > 0) {
            detail += ", ";
        }
        ProcessSingleParam(detail, paramList->params[i], isEnumConstruct, sourceManager, filePath);
    }
    size_t variadicIndex = paramList->variadicArgIndex;
    if (variadicIndex > 0) {
        detail += ", ...";
    }
}

void ItemResolverUtil::GetFuncNamedParam(std::string &detail, Cangjie::SourceManager *sourceManager,
    const std::string &filePath, const OwnedPtr<Cangjie::AST::FuncParam> &param)
{
#ifndef NO_EXCEPTIONS
    try {
#endif
        auto assignExpr = param->assignment.get();
        if (assignExpr && assignExpr->desugarExpr) {
            assignExpr = assignExpr->desugarExpr;
        }
        if (assignExpr && !assignExpr->ToString().empty()) {
            detail += " = ";
            AddTypeByNodeAndType(detail, filePath, assignExpr, sourceManager);
        }
#ifndef NO_EXCEPTIONS
    } catch (NullPointerException &e) {
        Trace::Log("Invoke compiler api catch a NullPointerException");
    }
#endif
}

void ItemResolverUtil::ResolveMacroParams(std::string &detail,
                                          const std::vector<OwnedPtr<FuncParamList>> &paramLists)
{
    for (auto &paramList : paramLists) {
        if (paramList && paramList->params.size() == ATTRIBUTE_MACRO_PARAM_NUM &&
            paramList->params[ATTRIBUTE_MACRO_PARAM_POSITION]) {
            detail = detail + "[" + paramList->params[ATTRIBUTE_MACRO_PARAM_POSITION]->identifier + ": Tokens]";
        }
    }
}

void ItemResolverUtil::ResolveMacroParamsInsert(std::string &detail,
                                                const std::vector<OwnedPtr<FuncParamList>> &paramLists)
{
    for (auto &paramList : paramLists) {
        if (paramList && paramList->params.size() == ATTRIBUTE_MACRO_PARAM_NUM &&
            paramList->params[ATTRIBUTE_MACRO_PARAM_POSITION]) {
            detail = detail + "[${1:" + paramList->params[ATTRIBUTE_MACRO_PARAM_POSITION]->identifier + ": Tokens}]";
        }
    }
}

void ItemResolverUtil::ResolveFuncDeclSignature(std::string &detail, const Cangjie::AST::FuncDecl &decl,
                                                Cangjie::SourceManager *sourceManager, bool isCompletionInsert,
                                                bool isAfterAT)
{
    std::string myFilePath = "";
    if (decl.outerDecl != nullptr &&
        decl.outerDecl->curFile != nullptr) { myFilePath = decl.outerDecl->curFile->filePath; }
    if (decl.curFile != nullptr) { myFilePath = decl.curFile->filePath; }
    if (decl.funcBody == nullptr) { return; }
    if (decl.identifier.Val() == "arrayInit1" || (decl.identifier.Val() == "arrayInit2" &&
        decl.fullPackageName == "std.core")) {
        return;
    }
    if (decl.TestAttr(Attribute::ENUM_CONSTRUCTOR)) {
        if (decl.outerDecl) {
            detail += decl.outerDecl->identifier + GetGenericParamByDecl(decl.outerDecl->GetGeneric()) + ".";
        }
    }
    detail += decl.identifier;
    if (isCompletionInsert && decl.TestAttr(Cangjie::AST::Attribute::MACRO_FUNC)) {
        ResolveMacroParams(detail, decl.funcBody->paramLists);
        return;
    }
    if (decl.funcBody->generic != nullptr && !decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR)) {
        detail += GetGenericParamByDecl(decl.funcBody->generic.get());
    }
    bool isCustomAnnotationFlag = IsCustomAnnotation(decl);
    if (isAfterAT && isCustomAnnotationFlag) {
        detail += "[";
    } else {
        detail += "(";
    }
    ResolveFuncParamsContext ctx{sourceManager, myFilePath, true};
    ResolveFuncParams(detail, decl.funcBody->paramLists,
                      decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR), ctx);
    if (isAfterAT && isCustomAnnotationFlag) {
        detail += "]";
    } else {
        detail += ")";
    }
}

void ItemResolverUtil::ResolveMacroDeclSignature(std::string &detail, const Cangjie::AST::MacroDecl &decl,
                                                 Cangjie::SourceManager *sourceManager)
{
    if (decl.desugarDecl == nullptr || decl.desugarDecl->funcBody == nullptr || decl.curFile == nullptr) {
        return;
    }
    detail += decl.identifier;
    if (sourceManager && decl.desugarDecl && decl.desugarDecl.get()->funcBody) {
        ResolveMacroParams(detail, decl.desugarDecl.get()->funcBody->paramLists);
        return;
    }
    detail += "(";
    ResolveFuncParamsContext ctx{sourceManager, decl.curFile->filePath, true};
    ResolveFuncParams(detail, decl.desugarDecl->funcBody->paramLists, false, ctx);
    detail += ")";
}

void ItemResolverUtil::ResolveFuncTypeParamSignature(std::string &detail,
                                                     const std::vector<OwnedPtr<Cangjie::AST::Type>> &paramTypes,
                                                     Cangjie::SourceManager *sourceManager,
                                                     const std::string &filePath,
                                                     bool needLastParam)
{
    if (paramTypes.empty()) {
        return;
    }
    bool firstParams = true;
    size_t paramCount = paramTypes.size();
    if (!needLastParam && paramCount > 0) {
        paramCount--;
    }
    for (size_t i = 0; i < paramCount; i++) {
        auto &paramType = paramTypes[i];
        if (!paramType) {
            continue;
        }
        if (!firstParams) {
            detail += ", ";
        }
        firstParams = false;
        bool getTypeByNodeAndType = GetString(*paramType->GetTy()) == "UnknownType"
                                        || (sourceManager && paramType->astKind == Cangjie::AST::ASTKind::FUNC_TYPE);
        if (paramType && !Ty::IsInitialTy(paramType->aliasTy)) {
            DealAliasType(paramType.get(), detail);
        } else if (getTypeByNodeAndType) {
            ItemResolverUtil::AddTypeByNodeAndType(detail, filePath, paramType.get(), sourceManager);
        } else {
            if (!paramType->typeParameterName.empty()) {
                detail += paramType->typeParameterName + ": ";
            }
            detail += GetString(*paramType->GetTy());
        }
    }
}

void ItemResolverUtil::GenerateUniqueParamName(
    std::string &detail, std::unordered_set<std::string> &parameterNameSet, size_t &parameterNum)
{
    std::string defaultName = "arg" + std::to_string(parameterNum);
    while (parameterNameSet.find(defaultName) != parameterNameSet.end()) {
        parameterNum++;
        defaultName = "arg" + std::to_string(parameterNum);
    }
    detail += defaultName + ": ";
    parameterNameSet.insert(defaultName);
}

void ItemResolverUtil::ResolveFuncTypeParamInsert(std::string &detail,
                                                  const std::vector<OwnedPtr<Cangjie::AST::Type>> &paramTypes,
                                                  Cangjie::SourceManager *sourceManager,
                                                  const std::string &filePath,
                                                  int &numParm,
                                                  bool needLastParam,
                                                  bool needDefaultParamName)
{
    if (paramTypes.empty()) {
        return;
    }
    bool firstParams = true;
    size_t paramCount = paramTypes.size();
    if (!needLastParam && paramCount > 0) {
        paramCount--;
    }
    std::unordered_set<std::string> parameterNameSet;
    size_t parameterNum = 1;
    for (size_t i = 0; i < paramCount; i++) {
        auto &paramType = paramTypes[i];
        if (!paramType) {
            continue;
        }
        if (!firstParams) {
            detail += ", ";
        }
        if (numParm >= 0) {
            detail += "${" + std::to_string(numParm) + ":";
            numParm++;
        }
        std::string paramInsert;
        if (paramType->typeParameterName.empty() && needDefaultParamName) {
            GenerateUniqueParamName(paramInsert, parameterNameSet, parameterNum);
        }
        bool getTypeByNodeAndType = GetString(*paramType->GetTy()) == "UnknownType" ||
                                    (sourceManager && (paramType->astKind == Cangjie::AST::ASTKind::FUNC_TYPE ||
                                                          paramType->astKind == Cangjie::AST::ASTKind::TUPLE_TYPE));
        if (paramType && !Ty::IsInitialTy(paramType->aliasTy)) {
            ItemResolverUtil::DealAliasType(paramType.get(), paramInsert);
        } else if (getTypeByNodeAndType) {
            ItemResolverUtil::AddTypeByNodeAndType(paramInsert, filePath, paramType.get(), sourceManager);
        } else {
            if (!paramType->typeParameterName.empty()) {
                paramInsert += paramType->typeParameterName + ": ";
                parameterNameSet.insert(paramType->typeParameterName);
            }
            paramInsert += GetString(*paramType->GetTy());
        }
        detail += EscapeSnippetText(paramInsert);
        firstParams = false;
        if (numParm >= 0) {
            detail += "}";
        }
    }
}

int ItemResolverUtil::ResolveFuncParamInsert(std::string &detail, const std::string myFilePath,
    Ptr<Cangjie::AST::FuncParam> param, int numParm, Cangjie::SourceManager *sourceManager, bool isEnumConstruct)
{
    std::string paramName = isEnumConstruct ? "" : param->identifier.GetRawText();
    if (keyMap.find(paramName) != keyMap.end()) {
        paramName = "`" + paramName + "`";
    }

    auto resolveTypeName = [param, sourceManager, myFilePath](std::string &out, bool includeTupleCheck) {
        std::string tyName{};
        if (param->type) {
            tyName = ResolveTypeSignature(*param->type);
        }
        if (tyName.empty()) {
            tyName = GetString(*param->GetTy());
        }
        bool byNodeAndType = param->type != nullptr &&
            (tyName == "UnknownType" ||
             (sourceManager && (param->type->astKind == Cangjie::AST::ASTKind::FUNC_TYPE ||
                                (includeTupleCheck && param->type->astKind == Cangjie::AST::ASTKind::TUPLE_TYPE))));
        if (param->type && !Ty::IsInitialTy(param->type->aliasTy)) {
            DealAliasType(param->type.get(), out);
            return;
        }
        if (byNodeAndType) {
            std::string typeName{};
            ItemResolverUtil::AddTypeByNodeAndType(typeName, myFilePath, param->type.get(), sourceManager);
            out += typeName.empty() ? tyName : typeName;
            return;
        }
        out += (param->GetTy() ? tyName : "");
    };

    auto handleNamed = [&detail, paramName, resolveTypeName, param, myFilePath, sourceManager](int cur) {
        detail += (paramName.empty() ? "" : (paramName + ": "));
        detail += "${" + std::to_string(cur) + ":";
        cur++;
        auto assignExpr = param->assignment.get();
        if (assignExpr && assignExpr->desugarExpr) {
            assignExpr = assignExpr->desugarExpr;
        }
        bool hasDefault = param->GetTy() && assignExpr && !assignExpr->ToString().empty();
        std::string paramInsert;
        resolveTypeName(paramInsert, true);
        if (hasDefault) {
            paramInsert += " = ";
            ItemResolverUtil::AddTypeByNodeAndType(paramInsert, myFilePath, assignExpr, sourceManager);
        }
        detail += EscapeSnippetText(paramInsert);
        return cur;
    };

    auto handlePositional = [&detail, paramName, resolveTypeName](int cur) {
        detail += "${" + std::to_string(cur) + ":";
        cur++;
        std::string paramInsert = paramName.empty() ? "" : (paramName + ": ");
        resolveTypeName(paramInsert, false);
        detail += EscapeSnippetText(paramInsert);
        return cur;
    };

    numParm = param->isNamedParam ? handleNamed(numParm) : handlePositional(numParm);
    return numParm;
}

std::string ItemResolverUtil::ResolveFollowLambdaSignature(const Cangjie::AST::Node &node,
    Cangjie::SourceManager *sourceManager, const std::string &initFuncReplace)
{
    std::string signature;
    return Meta::match(node)(
        [&signature, sourceManager, initFuncReplace](const Cangjie::AST::FuncDecl &decl) {
            ResolveFollowLambdaFuncSignature(signature, decl, sourceManager, initFuncReplace);
            return signature;
        },
        [&signature, sourceManager, initFuncReplace](const Cangjie::AST::PrimaryCtorDecl &decl) {
            ResolveFollowLambdaFuncSignature(signature, decl, sourceManager, initFuncReplace);
            return signature;
        },
        [&signature, sourceManager, initFuncReplace](const Cangjie::AST::VarDecl &decl) {
            ResolveFollowLambdaVarSignature(signature, decl, sourceManager, initFuncReplace);
            return signature;
        },
        [&signature]() { return signature; });
}

std::string ItemResolverUtil::ResolveFollowLambdaInsert(const Cangjie::AST::Node &node,
    Cangjie::SourceManager *sourceManager, const std::string &initFuncReplace)
{
    std::string insert;
    return Meta::match(node)(
        [&insert, sourceManager, initFuncReplace](const Cangjie::AST::FuncDecl &decl) {
            ResolveFollowLambdaFuncInsert(insert, decl, sourceManager, initFuncReplace);
            return insert;
        },
        [&insert, sourceManager, initFuncReplace](const Cangjie::AST::PrimaryCtorDecl &decl) {
            ResolveFollowLambdaFuncInsert(insert, decl, sourceManager, initFuncReplace);
            return insert;
        },
        [&insert, sourceManager, initFuncReplace](const Cangjie::AST::VarDecl &decl) {
            ResolveFollowLambdaVarInsert(insert, decl, sourceManager, initFuncReplace);
            return insert;
        },
        [&insert]() { return insert; });
}

template<typename T>
void ItemResolverUtil::ResolveFollowLambdaFuncSignature(std::string &detail, const T &decl,
    Cangjie::SourceManager *sourceManager, const std::string &initFuncReplace)
{
    if (decl.TestAttr(Cangjie::AST::Attribute::MACRO_FUNC) || !decl.funcBody
        || decl.funcBody->paramLists.empty()) {
        return;
    }
    // no Curring, so just the first paramLists
    auto &paramList = decl.funcBody->paramLists.front();
    if (!paramList || paramList->params.empty()) {
        return;
    }
    auto &lastParam = paramList->params.back();
    if (!lastParam) {
        return;
    }
    if (!lastParam->type || lastParam->type->astKind != ASTKind::FUNC_TYPE) {
        return;
    }
    auto funcType = DynamicCast<FuncType *>(lastParam->type.get());
    if (!funcType) {
        return;
    }
    std::string signature;
    std::string myFilePath;
    if (decl.outerDecl != nullptr &&
        decl.outerDecl->curFile != nullptr) { myFilePath = decl.outerDecl->curFile->filePath; }
    if (decl.curFile != nullptr) { myFilePath = decl.curFile->filePath; }
    bool isInvalid =
        decl.astKind == ASTKind::FUNC_DECL
        && (decl.identifier.Val().compare("arrayInit1") == 0 || decl.identifier.Val().compare("arrayInit2") == 0)
        && decl.fullPackageName.compare("std.core") == 0;
    if (isInvalid) {
        return;
    }
    signature += decl.identifier;
    if (decl.funcBody->generic != nullptr && !decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR)) {
        signature += ItemResolverUtil::GetGenericParamByDecl(decl.funcBody->generic.get());
    }
    DealEmptyParamFollowLambda(decl, sourceManager, paramList, signature, myFilePath);
    ItemResolverUtil::ResolveFuncTypeParamSignature(signature, funcType->paramTypes,
        sourceManager, myFilePath);
    signature += " => ";
    if (funcType->retType && !ItemResolverUtil::FetchTypeString(*funcType->retType).empty()) {
        ItemResolverUtil::DealTypeDetail(signature, funcType->retType.get(),
            myFilePath, sourceManager);
    }
    signature += " }";
    if (!initFuncReplace.empty()) {
        auto len = static_cast<long long>(decl.identifier.Val().size());
        signature = signature.replace(signature.begin(), signature.begin() + len, initFuncReplace);
    }
    detail = signature;
}

template <typename T>
void ItemResolverUtil::DealEmptyParamFollowLambda(const T &decl, Cangjie::SourceManager *sourceManager,
    OwnedPtr<Cangjie::AST::FuncParamList> &paramList, std::string &signature, const std::string &myFilePath)
{
    if (paramList->params.size() == 1) {
        signature += " { ";
    } else {
        signature += "(";
        ResolveFuncParamsContext ctx{sourceManager, myFilePath, false};
        ResolveFuncParams(signature, decl.funcBody->paramLists,
            decl.TestAttr(Attribute::ENUM_CONSTRUCTOR), ctx);
        signature += ") { ";
    }
}

void ItemResolverUtil::ResolveFollowLambdaVarSignature(std::string &detail, const Cangjie::AST::VarDecl &decl,
    Cangjie::SourceManager *sourceManager, const std::string &initFuncReplace)
{
    (void)initFuncReplace;
    if (!decl.type || decl.type->astKind != ASTKind::FUNC_TYPE) {
        return;
    }
    std::string signature = decl.identifier;
    std::string myFilePath;
    if (decl.outerDecl != nullptr &&
        decl.outerDecl->curFile != nullptr) { myFilePath = decl.outerDecl->curFile->filePath; }
    if (decl.curFile != nullptr) { myFilePath = decl.curFile->filePath; }
    auto funcType = DynamicCast<FuncType *>(decl.type.get());
    if (!funcType) {
        return;
    }
    if (funcType->paramTypes.empty()) {
        return;
    }
    auto lastType = funcType->paramTypes.back().get();
    if (!lastType || lastType->astKind != ASTKind::FUNC_TYPE) {
        return;
    }
    auto lastFuncType = DynamicCast<FuncType *>(lastType.get());
    if (!lastFuncType) {
        return;
    }

    std::string flSignature = decl.identifier;
    if (funcType->paramTypes.size() == 1) {
        flSignature += " { ";
    } else {
        flSignature += "(";
        ItemResolverUtil::ResolveFuncTypeParamSignature(flSignature, funcType->paramTypes,
            sourceManager, myFilePath, false);
        flSignature += ") { ";
    }
    ItemResolverUtil::ResolveFuncTypeParamSignature(flSignature, lastFuncType->paramTypes,
        sourceManager, myFilePath);
    flSignature += " => ";
    if (lastFuncType->retType && !ItemResolverUtil::FetchTypeString(*lastFuncType->retType).empty()) {
        ItemResolverUtil::DealTypeDetail(flSignature, lastFuncType->retType.get(),
            myFilePath, sourceManager);
    }
    flSignature += " }";
    detail = flSignature;
}

template<typename T>
void ItemResolverUtil::ResolveFollowLambdaFuncInsert(std::string &detail, const T &decl,
    Cangjie::SourceManager *sourceManager, const std::string &initFuncReplace)
{
    if (decl.TestAttr(Cangjie::AST::Attribute::MACRO_FUNC) || !decl.funcBody
        || decl.funcBody->paramLists.empty()) {
        return;
    }
    // no Curring, so just the first paramLists
    auto &paramList = decl.funcBody->paramLists.front();
    if (!paramList || paramList->params.empty()) {
        return;
    }
    auto &lastParam = paramList->params.back();
    if (!lastParam) {
        return;
    }
    if (!lastParam->type || lastParam->type->astKind != ASTKind::FUNC_TYPE) {
        return;
    }
    auto funcType = DynamicCast<FuncType *>(lastParam->type.get());
    if (!funcType) {
        return;
    }
    std::string myFilePath;
    if (decl.outerDecl != nullptr &&
        decl.outerDecl->curFile != nullptr) { myFilePath = decl.outerDecl->curFile->filePath; }
    myFilePath = (decl.curFile != nullptr) ? decl.curFile->filePath : myFilePath;
    bool isInvalid =
        decl.astKind == ASTKind::FUNC_DECL
        && (decl.identifier.Val().compare("arrayInit1") == 0 || decl.identifier.Val().compare("arrayInit2") == 0)
        && decl.fullPackageName.compare("std.core") == 0;
    if (isInvalid) {
        return;
    }
    std::string insertText = decl.identifier;
    int numParm = BuildLambdaFuncPreParamInsert(decl, sourceManager, paramList, myFilePath, insertText);
    int temp = -1;
    ItemResolverUtil::ResolveFuncTypeParamInsert(insertText, funcType->paramTypes, sourceManager,
        myFilePath, temp, true, true);
    insertText += " => ";
    AppendLambdaReturnTypeInsert(insertText, funcType->retType.get(), numParm, myFilePath, sourceManager);
    insertText += " }";
    if (!initFuncReplace.empty()) {
        auto len = static_cast<long long>(decl.identifier.Val().size());
        insertText = insertText.replace(insertText.begin(), insertText.begin() + len, initFuncReplace);
    }
    detail = insertText;
}

template <typename T>
int ItemResolverUtil::BuildLambdaFuncPreParamInsert(const T &decl, Cangjie::SourceManager *sourceManager,
    OwnedPtr<Cangjie::AST::FuncParamList> &paramList, const std::string &myFilePath, std::string &insertText)
{
    int numParm = 1;
    bool isEnumConstruct = false;
    if (!decl.TestAttr(Attribute::ENUM_CONSTRUCTOR)) {
        numParm = AddGenericInsertByDecl(insertText, decl.GetGeneric()) + 1;
        if (((decl.identifier.Val().compare("init") == 0 && decl.astKind == ASTKind::FUNC_DECL) ||
                decl.astKind == ASTKind::PRIMARY_CTOR_DECL) && decl.outerDecl != nullptr) {
            std::string temp = "";
            numParm = AddGenericInsertByDecl(temp, decl.outerDecl->GetGeneric()) + 1;
        }
    } else {
        isEnumConstruct = true;
    }
    size_t paramCount = paramList->params.size();
    if (paramCount > 0) {
        paramCount--;
    }
    if (paramList->params.size() == 1) {
        insertText += " { ";
    } else {
        insertText += "(";
        bool firstParams = true;
        for (size_t i = 0; i < paramCount; i++) {
            auto &param = paramList->params[i];
            if (param == nullptr) {
                continue;
            }
            if (!firstParams) {
                insertText += ", ";
            }
            numParm = ResolveFuncParamInsert(insertText, myFilePath, param.get(),
                numParm, sourceManager, isEnumConstruct);
            firstParams = false;
            insertText += "}";
        }
        insertText += ") { ";
    }

    return numParm;
}

void ItemResolverUtil::ResolveFollowLambdaVarInsert(std::string &detail, const Cangjie::AST::VarDecl &decl,
    Cangjie::SourceManager *sourceManager, const std::string &initFuncReplace)
{
    (void)initFuncReplace;
    if (!decl.type || decl.type->astKind != ASTKind::FUNC_TYPE) {
        return;
    }
    std::string signature = decl.identifier;
    std::string myFilePath;
    if (decl.outerDecl != nullptr &&
        decl.outerDecl->curFile != nullptr) { myFilePath = decl.outerDecl->curFile->filePath; }
    if (decl.curFile != nullptr) { myFilePath = decl.curFile->filePath; }
    auto funcType = DynamicCast<FuncType *>(decl.type.get());
    if (!funcType) {
        return;
    }
    if (funcType->paramTypes.empty()) {
        return;
    }
    auto lastType = funcType->paramTypes.back().get();
    if (!lastType || lastType->astKind != ASTKind::FUNC_TYPE) {
        return;
    }
    auto lastFuncType = DynamicCast<FuncType *>(lastType.get());
    if (!lastFuncType) {
        return;
    }
    std::string flInsertText = decl.identifier;
    int flNumParm = 1;
    if (funcType->paramTypes.size() == 1) {
        flInsertText += " { ";
    } else {
        flInsertText += "(";
        ItemResolverUtil::ResolveFuncTypeParamInsert(flInsertText, funcType->paramTypes,
            sourceManager, myFilePath, flNumParm, false);
        flInsertText += ") { ";
    }
    int temp = -1;
    ItemResolverUtil::ResolveFuncTypeParamInsert(flInsertText, lastFuncType->paramTypes,
        sourceManager, myFilePath, temp, true, true);
    flInsertText += " => ";
    AppendLambdaReturnTypeInsert(flInsertText, lastFuncType->retType.get(), flNumParm, myFilePath, sourceManager);
    flInsertText += " }";
    detail = flInsertText;
}

void ItemResolverUtil::ResolveParamListFuncTypeVarDecl(const Cangjie::AST::Node &node, std::string &label,
    std::string &insertText, SourceManager *sourceManager)
{
    auto decl = dynamic_cast<const Cangjie::AST::VarDecl*>(&node);
    if (!decl || !decl->type || decl->type->astKind != ASTKind::FUNC_TYPE) {
        return;
    }
    std::string signature = decl->identifier;
    std::string myFilePath;
    if (decl->outerDecl != nullptr &&
        decl->outerDecl->curFile != nullptr) { myFilePath = decl->outerDecl->curFile->filePath; }
    if (decl->curFile != nullptr) { myFilePath = decl->curFile->filePath; }
    auto funcType = DynamicCast<FuncType *>(decl->type.get());
    if (!funcType) {
        return;
    }
    signature += "(";
    ItemResolverUtil::ResolveFuncTypeParamSignature(signature, funcType->paramTypes,
        sourceManager, myFilePath);
    signature += ")";
    label = signature;
    insertText = decl->identifier;
    insertText += "(";
    int numParm = 1;
    ItemResolverUtil::ResolveFuncTypeParamInsert(insertText, funcType->paramTypes, sourceManager,
        myFilePath, numParm);
    insertText += ")";
}

template<typename T>
void GetFilePath(std::string &myFilePath, const T &decl)
{
    if (decl.outerDecl != nullptr &&
        decl.outerDecl->curFile != nullptr) {
        myFilePath = decl.outerDecl->curFile->filePath;
    }
    if (decl.curFile != nullptr) {
        myFilePath = decl.curFile->filePath;
    }
}

template<typename T>
void ItemResolverUtil::ResolveFuncLikeDeclInsert(std::string &detail, const T &decl,
                                                 Cangjie::SourceManager *sourceManager, bool isAfterAT)
{
    std::string myFilePath = "";
    GetFilePath(myFilePath, decl);
    detail += decl.identifier;
    if (decl.TestAttr(Cangjie::AST::Attribute::MACRO_FUNC)) {
        ResolveMacroParamsInsert(detail, decl.funcBody->paramLists);
        return;
    }
    int numParm = 1;
    bool isEnumConstruct = false;
    if (!decl.TestAttr(Cangjie::AST::Attribute::ENUM_CONSTRUCTOR)) {
        numParm = AddGenericInsertByDecl(detail, decl.GetGeneric()) + 1;
        if (((decl.identifier.Val().compare("init") == 0 && decl.astKind == ASTKind::FUNC_DECL) ||
             decl.astKind == ASTKind::PRIMARY_CTOR_DECL) && decl.outerDecl != nullptr) {
            std::string temp = "";
            numParm = AddGenericInsertByDecl(temp, decl.outerDecl->GetGeneric()) + 1;
        }
    } else {
        isEnumConstruct = true;
    }
    bool isCustomAnnotationFlag = IsCustomAnnotation(decl);
    detail += ((isAfterAT && isCustomAnnotationFlag) ? "[" : "(");
    // append params
    bool firstParams = true;
    if (decl.funcBody == nullptr || decl.funcBody->paramLists.empty()) { return; }
    auto paramList = decl.funcBody->paramLists[0].get();
    for (auto &param : paramList->params) {
        if (!firstParams) {
            detail += ", ";
        }
        if (param) {
            numParm = ResolveFuncParamInsert(detail, myFilePath, param.get(), numParm, sourceManager, isEnumConstruct);
        }
        firstParams = false;
        detail += "}";
    }
    if (isAfterAT && isCustomAnnotationFlag) {
        detail += "]";
    } else {
        detail += ")";
    }
}

void ItemResolverUtil::ResolveClassDeclDetail(std::string &detail, Cangjie::AST::ClassDecl &decl,
                                              Cangjie::SourceManager *sourceManager)
{
    detail = GetModifierByNode(decl);
    detail += "class ";
    detail += ResolveSignatureByNode(decl);
    // Do not display basic type -- Object.
    if (decl.inheritedTypes.size() == 0) {
        return;
    }
    if (decl.inheritedTypes.size() == 1 && decl.inheritedTypes[0]->GetTy()->IsObject()) {
        return;
    }
    detail += " <: ";
    bool isFirst = true;
    for (auto &iterFace : decl.inheritedTypes) {
        if (iterFace == nullptr || decl.curFile == nullptr || iterFace->GetTy()->IsObject()) {
            continue;
        }
        if (!isFirst) {
            detail += " & ";
        }
        DealTypeDetail(detail, iterFace.get(), decl.curFile->filePath, sourceManager);
        isFirst = false;
    }
}

void ItemResolverUtil::ResolveInterfaceDeclDetail(std::string &detail, Cangjie::AST::InterfaceDecl &decl,
                                                  Cangjie::SourceManager *sourceManager)
{
    detail = GetModifierByNode(decl);
    detail += "interface ";
    detail += ResolveSignatureByNode(decl);
    if (decl.inheritedTypes.empty()) {
        return;
    }
    detail += " extends ";
    bool firstInterface = true;
    for (auto &iterFace : decl.inheritedTypes) {
        if (iterFace == nullptr || decl.curFile == nullptr) { continue; }
        if (!firstInterface) {
            detail += ", ";
        }
        DealTypeDetail(detail, iterFace.get(), decl.curFile->filePath, sourceManager);
        firstInterface = false;
    }
}

void ItemResolverUtil::ResolveEnumDeclDetail(std::string &detail, const Cangjie::AST::EnumDecl &decl,
                                             Cangjie::SourceManager *sourceManager)
{
    detail = GetModifierByNode(decl);
    detail += "enum ";
    detail += ResolveSignatureByNode(decl);
    if (decl.inheritedTypes.size() == 0) {
        return;
    }
    detail += " <: ";
    bool isFirst = true;
    for (auto &type : decl.inheritedTypes) {
        if (type == nullptr || decl.curFile == nullptr) { continue; }
        if (!isFirst) {
            detail += " & ";
        }
        DealTypeDetail(detail, type.get(), decl.curFile->filePath, sourceManager);
        isFirst = false;
    }
}

void ItemResolverUtil::ResolveStructDeclDetail(std::string &detail, const Cangjie::AST::StructDecl &decl)
{
    detail = GetModifierByNode(decl);
    detail += "struct ";
    detail += ResolveSignatureByNode(decl);
}

void ItemResolverUtil::ResolveExtendDeclDetail(std::string &detail, const Cangjie::AST::ExtendDecl &decl,
                                               Cangjie::SourceManager *sourceManager)
{
    detail = GetModifierByNode(decl);
    detail += "extend";
    if (decl.generic) {
        detail += GetGenericParamByDecl(decl.generic.get());
    }
    if (decl.extendedType) {
        detail += " ";
        DealTypeDetail(detail, decl.extendedType.get(), decl.curFile ? decl.curFile->filePath : "", sourceManager);
    }
    if (decl.inheritedTypes.empty()) {
        return;
    }
    detail += " <: ";
    bool isFirst = true;
    for (auto &iterFace : decl.inheritedTypes) {
        if (iterFace == nullptr || decl.curFile == nullptr) {
            continue;
        }
        if (!isFirst) {
            detail += " & ";
        }
        DealTypeDetail(detail, iterFace.get(), decl.curFile->filePath, sourceManager);
        isFirst = false;
    }
}

void ItemResolverUtil::ResolveGenericParamDeclDetail(std::string &detail, const Cangjie::AST::GenericParamDecl &decl)
{
    detail += "genericParam ";
    detail += ResolveSignatureByNode(decl);
}

void ItemResolverUtil::ResolveTypeAliasDetail(std::string &detail, const Cangjie::AST::TypeAliasDecl &decl,
                                              Cangjie::SourceManager *sourceManager)
{
    detail += GetModifierByNode(decl);
    detail += "type ";
    detail += ResolveSignatureByNode(decl);
    if (decl.type == nullptr) {
        return;
    }
    detail += " = ";
    if (decl.curFile != nullptr && FetchTypeString(*decl.type.get()) == "UnknownType") {
        AddTypeByNodeAndType(detail, decl.curFile->filePath, decl.type.get(), sourceManager);
        return;
    }

    if (!ResolveTypeSignature(*decl.type).empty()) {
        detail += ResolveTypeSignature(*decl.type);
        return;
    }
    detail += FetchTypeString(*decl.type);
}

void ItemResolverUtil::DealTypeDetail(std::string &detail, Ptr<Cangjie::AST::Type> type,
                                      const std::string &filePath, Cangjie::SourceManager *sourceManager)
{
    if (!Ty::IsInitialTy(type->aliasTy)) {
        DealAliasType(type, detail);
        return;
    }
    std::string typeString{};
    typeString = ResolveTypeSignature(*type);
    if (typeString.empty()) {
        typeString = FetchTypeString(*type);
    }
    if (type && type->astKind == ASTKind::REF_TYPE && StartsWith(typeString, "Range")) {
        auto refTye = DynamicCast<RefType>(type);
        if (!refTye || refTye->typeArguments.empty()) {
            detail += typeString;
            return;
        }
        std::string typeName = refTye->ref.identifier.Val();
        auto paramType = DynamicCast<RefType>(refTye->typeArguments.begin()->get());
        if (paramType) {
            auto paramName = paramType->ref.identifier.Val();
            detail += (typeName + "<" + paramName + ">");
            return;
        }
    }
    if (CheckSourceType(type) || typeString == "UnknownType") {
        AddTypeByNodeAndType(detail, filePath, type, sourceManager);
        return;
    }
    detail += typeString;
}

void ItemResolverUtil::ResolveBuiltInDeclDetail(std::string &detail, const BuiltInDecl &decl)
{
    detail = GetModifierByNode(decl);
    detail += "Type ";
    detail += ResolveSignatureByNode(decl);
}

bool ItemResolverUtil::IsCustomAnnotation(const Cangjie::AST::Decl &decl)
{
    if (!decl.outerDecl) {
        return false;
    }
    auto outerDecl = decl.outerDecl;
    for (auto &annotation : outerDecl->annotations) {
        if (!annotation) {
            continue;
        }
        if (annotation->astKind == ASTKind::ANNOTATION) {
            return true;
        }
    }
    return false;
}

void ItemResolverUtil::DealAliasType(Ptr<Cangjie::AST::Type> type, std::string &detail)
{
    if (!type || !type->aliasTy) {
        return;
    }

    switch (type->astKind) {
        case ASTKind::TUPLE_TYPE:
            detail += GetTupleTypeString(type);
            break;
        case ASTKind::FUNC_TYPE:
            detail += GetFuncTypeString(type);
            break;
        case ASTKind::REF_TYPE:
            if (type->GetTy() && type->GetTy()->kind == Cangjie::AST::TypeKind::TYPE_VARRAY) {
                detail += GetTypeString(*type);
            } else {
                detail += ResolveTypeSignature(*type);
            }
            break;
        default:
            detail += ResolveTypeSignature(*type);
            break;
    }
}

std::string ItemResolverUtil::GetTupleTypeString(Ptr<Cangjie::AST::Type> type)
{
    auto tupleType = DynamicCast<TupleType>(type.get());
    if (!tupleType) {
        return "";
    }

    std::string name = "(";
    for (size_t i = 0; i < tupleType->fieldTypes.size(); ++i) {
        if (i > 0) {
            name += ", ";
        }
        name += GetTypeString(*tupleType->fieldTypes[i]);
    }
    name += ")";
    return name;
}

std::string ItemResolverUtil::GetFuncTypeString(Ptr<Cangjie::AST::Type> type)
{
    auto funcTy = DynamicCast<FuncTy>(type->aliasTy);
    if (!funcTy) {
        return "";
    }

    std::string name = "(";
    for (size_t i = 0; i < funcTy->typeArgs.size(); ++i) {
        if (i > 0) {
            name += ", ";
        }
        name += funcTy->typeArgs[i]->name;
    }
    name += ")";

    if (funcTy->retTy) {
        name += "->" + funcTy->retTy->name;
    }
    return name;
}

std::string ItemResolverUtil::GetTypeString(const Cangjie::AST::Type &type)
{
    std::string identifier{};
    return Meta::match(type)(
        [](const RefType &type) {
            if (type.GetTy() && type.TyKind() == Cangjie::AST::TypeKind::TYPE_VARRAY && !type.typeArguments.empty()) {
                auto paramType = type.typeArguments.begin()->get();
                auto varrayTy = DynamicCast<VArrayTy>(type.GetTy().Ty());
                if (!varrayTy || !paramType) {
                    return type.ref.identifier.Val();
                }
                auto name = "VArray<" + GetTypeString(*paramType) + ", $" + std::to_string(varrayTy->size) + ">";
                return name;
            }
            return type.ref.identifier.Val();
        },
        [](const Cangjie::AST::Type &type) {
            auto name = ResolveTypeSignature(type);
            return name;
        },
        [identifier]() { return identifier; });
}

// ========== ResolveTypeSignature - position-independent Type signature ==========

std::string ItemResolverUtil::ResolveTypeSignature(const Cangjie::AST::Type &type)
{
    switch (type.astKind) {
        case ASTKind::INVALID_TYPE:
            return ResolveInvalidTypeSignature(static_cast<const InvalidType &>(type));
        case ASTKind::REF_TYPE:
            return ResolveRefTypeSignature(static_cast<const RefType &>(type));
        case ASTKind::THIS_TYPE:
            return ResolveThisTypeSignature(static_cast<const ThisType &>(type));
        case ASTKind::PRIMITIVE_TYPE:
            return ResolvePrimitiveTypeSignature(static_cast<const PrimitiveType &>(type));
        case ASTKind::PAREN_TYPE:
            return ResolveParenTypeSignature(static_cast<const ParenType &>(type));
        case ASTKind::QUALIFIED_TYPE:
            return ResolveQualifiedTypeSignature(static_cast<const QualifiedType &>(type));
        case ASTKind::OPTION_TYPE:
            return ResolveOptionTypeSignature(static_cast<const OptionType &>(type));
        case ASTKind::CONSTANT_TYPE:
            return ResolveConstantTypeSignature(static_cast<const ConstantType &>(type));
        case ASTKind::VARRAY_TYPE:
            return ResolveVArrayTypeSignature(static_cast<const VArrayType &>(type));
        case ASTKind::FUNC_TYPE:
            return ResolveFuncTypeSignature(static_cast<const FuncType &>(type));
        case ASTKind::TUPLE_TYPE:
            return ResolveTupleTypeSignature(static_cast<const TupleType &>(type));
        default:
            if (type.GetTy()) {
                return type.GetTy()->String();
            }
            return "";
    }
}

std::string ItemResolverUtil::ResolveInvalidTypeSignature(const InvalidType & /*type*/)
{
    return "<invalid>";
}

std::string ItemResolverUtil::ResolveRefTypeSignature(const RefType &type)
{
    std::string result = type.ref.identifier.Val();
    if (!type.typeArguments.empty()) {
        result += "<";
        for (size_t i = 0; i < type.typeArguments.size(); ++i) {
            if (i > 0) {
                result += ", ";
            }
            result += ResolveTypeSignature(*type.typeArguments[i]);
        }
        result += ">";
    }
    return result;
}

std::string ItemResolverUtil::ResolveThisTypeSignature(const ThisType & /*type*/)
{
    return "This";
}

std::string ItemResolverUtil::ResolvePrimitiveTypeSignature(const PrimitiveType &type)
{
    return type.str.empty() ? Cangjie::AST::Ty::KindName(type.kind) : type.str;
}

std::string ItemResolverUtil::ResolveParenTypeSignature(const ParenType &type)
{
    CJC_ASSERT(type.type != nullptr);
    return "(" + ResolveTypeSignature(*type.type) + ")";
}

std::string ItemResolverUtil::ResolveQualifiedTypeSignature(const QualifiedType &type)
{
    CJC_ASSERT(type.baseType != nullptr);
    std::string result = ResolveTypeSignature(*type.baseType);
    result += ".";
    result += type.field.GetRawText();
    if (!type.typeArguments.empty()) {
        result += "<";
        for (size_t i = 0; i < type.typeArguments.size(); ++i) {
            if (i > 0) {
                result += ", ";
            }
            result += ResolveTypeSignature(*type.typeArguments[i]);
        }
        result += ">";
    }
    return result;
}

std::string ItemResolverUtil::ResolveOptionTypeSignature(const OptionType &type)
{
    size_t count = (type.questNum > 0) ? type.questNum : type.questVector.size();
    std::string result(count, '?');
    CJC_ASSERT(type.componentType != nullptr);
    result += ResolveTypeSignature(*type.componentType);
    return result;
}

std::string ItemResolverUtil::ResolveConstantTypeSignature(const ConstantType &type)
{
    if (!type.constantExpr) {
        return "$?";
    }
    return "$" + type.constantExpr->ToString();
}

std::string ItemResolverUtil::ResolveVArrayTypeSignature(const VArrayType &type)
{
    CJC_ASSERT(type.typeArgument != nullptr);
    std::string result = "VArray<" + ResolveTypeSignature(*type.typeArgument);
    if (type.constantType) {
        result += ", " + ResolveTypeSignature(*type.constantType);
    }
    result += ">";
    return result;
}

std::string ItemResolverUtil::ResolveFuncTypeSignature(const FuncType &type)
{
    std::string result = "(";
    for (size_t i = 0; i < type.paramTypes.size(); ++i) {
        if (i > 0) {
            result += ", ";
        }
        CJC_ASSERT(type.paramTypes[i] != nullptr);
        result += ResolveTypeSignature(*type.paramTypes[i]);
    }
    result += ")";
    if (type.retType) {
        result += " -> " + ResolveTypeSignature(*type.retType);
    }
    return result;
}

std::string ItemResolverUtil::ResolveTupleTypeSignature(const TupleType &type)
{
    std::string result = "(";
    for (size_t i = 0; i < type.fieldTypes.size(); ++i) {
        if (i > 0) {
            result += ", ";
        }
        CJC_ASSERT(type.fieldTypes[i] != nullptr);
        result += ResolveTypeSignature(*type.fieldTypes[i]);
    }
    result += ")";
    return result;
}
} // namespace ark
