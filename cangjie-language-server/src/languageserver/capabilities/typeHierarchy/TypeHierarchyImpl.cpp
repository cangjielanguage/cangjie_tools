// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "TypeHierarchyImpl.h"
#include "../../CompilerCangjieProject.h"

using namespace std;
using namespace Cangjie;
using namespace Cangjie::AST;
using namespace Cangjie::Meta;
namespace {
    const std::unordered_map<ASTKind, ark::SymbolKind> AST2Symbol = {
        {ASTKind::CLASS_DECL,     ark::SymbolKind::CLASS},
        {ASTKind::INTERFACE_DECL, ark::SymbolKind::INTERFACE_DECL},
        {ASTKind::ENUM_DECL,      ark::SymbolKind::ENUM},
        {ASTKind::STRUCT_DECL,    ark::SymbolKind::STRUCT}
    };
    const vector<std::string> kernelLib = {"cangjieJS", "compress", "crypto", "encoding", "net", "numeric",
                                           "serialization", "std"};
}

namespace ark {
thread_local std::string TypeHierarchyImpl::curFilePath = "";
thread_local Position TypeHierarchyImpl::curPos;

bool IsInheritableDecl(const Decl &decl)
{
    return decl.astKind == ASTKind::CLASS_DECL || decl.astKind == ASTKind::INTERFACE_DECL ||
           decl.astKind == ASTKind::EXTEND_DECL || decl.astKind == ASTKind::ENUM_DECL ||
           decl.astKind == ASTKind::STRUCT_DECL;
}
// get TypeHierarchyItem by Decl
TypeHierarchyItem TypeHierarchyImpl::TypeHierarchyFrom(Ptr<const Decl> decl)
{
    TypeHierarchyItem result;
    if (decl != nullptr && IsInheritableDecl(*decl) && AST2Symbol.find(decl->astKind) != AST2Symbol.end()) {
        string path = decl->curFile->filePath;
        CompilerCangjieProject::GetInstance()->GetRealPath(path);
        result.uri.file = URI::URIFromAbsolutePath(path).ToString();
        result.kind = AST2Symbol.find(decl->astKind)->second;
        result.name = decl->identifier;
        result.range.start = decl->begin;
        result.range.end = decl->end;
        int length = static_cast<int>(CountUnicodeCharacters(decl->identifier));
        if (!decl->identifierForLsp.empty()) {
            length = static_cast<int>(CountUnicodeCharacters(decl->identifierForLsp));
        }
        Range range = GetDeclRange(*decl, length);
        // deal Chinese
        ArkAST *arkAst = CompilerCangjieProject::GetInstance()->GetArkAST(path);
        if (arkAst != nullptr) {
            PositionUTF8ToIDE(arkAst->tokens, result.range.start, *decl);
            PositionUTF8ToIDE(arkAst->tokens, result.range.end, *decl);
            PositionUTF8ToIDE(arkAst->tokens, range.start, *decl);
            PositionUTF8ToIDE(arkAst->tokens, range.end, *decl);
        }
        result.selectionRange = TransformFromChar2IDE(range);
        result.range = TransformFromChar2IDE(result.range);
        // deal kernel lib
        for (const auto &item : kernelLib) {
            if (decl->fullPackageName.rfind(item, 0) == 0) {
                result.uri.file = URI::URIFromAbsolutePath(curFilePath).ToString();
                result.selectionRange.start = curPos;
                result.selectionRange.end.line = curPos.line;
                result.selectionRange.end.column = curPos.column + 1;
                result.isKernel = true;
                break;
            }
        }
    }
    return result;
}

void DealTypeAliasDecl(Ptr<Decl> &decl)
{   /*
        //TypeAliasDecl
        class CP{
        }
        type NEWCP = CP // supoort this NEWCP Position typehierarchy
    */
    if (decl == nullptr) {
        return;
    }
    if (ark::Is<Cangjie::AST::TypeAliasDecl>(decl.get())) {
        auto typeAliasDecl = dynamic_cast<const TypeAliasDecl*>(decl.get());
        if (!typeAliasDecl || !typeAliasDecl->type) { return; }
        decl = ItemResolverUtil::GetDeclByTy(typeAliasDecl->type->GetTy().get());
    }
}

// prepareTypeHierarchy entrance
void TypeHierarchyImpl::FindTypeHierarchyImpl(const ark::ArkAST &ast, TypeHierarchyItem &result, Cangjie::Position pos)
{
    Logger &logger = Logger::Instance();
    logger.LogMessage(MessageType::MSG_LOG, "TypeHierarchyImpl::FindTypeHierarchyImpl in.");
    // update pos fileID
    pos.fileID = ast.fileID;
    curPos.column = pos.column;
    curPos.line = pos.line;
    curPos.fileID = pos.fileID;
    if (ast.file == nullptr) {
        return;
    }
    curFilePath = ast.file->filePath;
    // adjust position from IDE to AST
    pos = PosFromIDE2Char(pos);
    PositionIDEToUTF8(ast.tokens, pos, *ast.file);
    std::vector<Symbol *> syms;
    std::vector<Ptr<Cangjie::AST::Decl>> decls;
    Ptr<Decl> decl = ast.GetDeclByPosition(pos, syms, decls, {true, false});
    DealTypeAliasDecl(decl);
    if (decl == nullptr) {
        return;
    }
    /*
        primary constructor/constructor
        class CP{
            CP(){}
        }
        var cp = CP() // supoort this CP Position typehierarchy
    */
    if (decl->TestAttr(Cangjie::AST::Attribute::PRIMARY_CONSTRUCTOR) ||
        decl->TestAttr(Cangjie::AST::Attribute::CONSTRUCTOR)) {
        Ptr<const Decl> realDecl = decl->outerDecl;
        result = TypeHierarchyFrom(realDecl);
        result.isChildOrSuper = false;
        return;
    }
    if (!IsInheritableDecl(*decl)) {
        return;
    }
    result = TypeHierarchyFrom(decl);
    result.isChildOrSuper = false;
    result.symbolId = GetSymbolId(*decl);
    if (!IsCommonSpecificSymbol(decl)) {
        return;
    }
    auto index = ark::CompilerCangjieProject::GetInstance()->GetIndex();
    if (!index) {
        return;
    }
    auto symFromIndex = index->GetAimSymbol(*decl);
    if (symFromIndex.IsInvalidSym() || symFromIndex.location.fileUri.empty() || symFromIndex.isCjoSym) {
        return;
    }
    result.uri.file = URI::URIFromAbsolutePath(symFromIndex.location.fileUri).ToString();
}

// supertypes entrance
void TypeHierarchyImpl::FindSuperTypesImpl(std::set<TypeHierarchyItem> &results,
                                           const TypeHierarchyItem &hierarchyItem)
{
    Trace::Log("TypeHierarchyImpl::FindSuperTypesImpl in.");
    if (hierarchyItem.isKernel && hierarchyItem.isChildOrSuper) {
        return;
    }
    if (hierarchyItem.symbolId == lsp::INVALID_SYMBOL_ID) {
        return;
    }
    // LCOV_EXCL_START
    auto index = CompilerCangjieProject::GetInstance()->GetIndex();
    if (!index) {
        return;
    }

    auto id = hierarchyItem.symbolId;
    std::unordered_set<lsp::SymbolID> superTypeIds;

    lsp::RelationsRequest inheritReq{id, lsp::RelationKind::BASE_OF};
    index->Relations(inheritReq, [&inheritReq, &superTypeIds](const lsp::Relation &spo) {
        // Subject    P    Object
        // ^               ^
        // SubType         SuperType
        if (spo.object == inheritReq.id && spo.predicate == inheritReq.predicate) {
            superTypeIds.emplace(spo.subject);
        }
    });

    lsp::RelationsRequest extendReq{id, lsp::RelationKind::EXTEND};
    index->Relations(extendReq, [&extendReq, &superTypeIds](const lsp::Relation &spo) {
        // Subject    P    Object
        // ^               ^
        // SubType         SuperType
        if (spo.object == extendReq.id && spo.predicate == extendReq.predicate) {
            superTypeIds.emplace(spo.subject);
        }
    });

    lsp::LookupRequest lookupReq{superTypeIds};
    index->Lookup(lookupReq, [&results](const lsp::Symbol &sym) {
        TypeHierarchyItem item;
        item.uri.file = URI::URIFromAbsolutePath(sym.location.fileUri).ToString();
        item.kind = AST2Symbol.find(sym.kind)->second;
        item.name = sym.name;
        auto range = TransformFromChar2IDE({sym.location.begin, sym.location.end});
        item.selectionRange = item.range = range;
        item.isKernel = false;
        item.symbolId = sym.id;
        results.insert(item);
    });
    // LCOV_EXCL_STOP
}

// subtypes entrance
void TypeHierarchyImpl::FindSubTypesImpl(std::set<TypeHierarchyItem> &results,
                                         const TypeHierarchyItem &hierarchyItem)
{
    Trace::Log("TypeHierarchyImpl::FindSubTypesImpl in.");
    if (hierarchyItem.isKernel && hierarchyItem.isChildOrSuper) {
        return;
    }
    if (hierarchyItem.symbolId == lsp::INVALID_SYMBOL_ID) {
        return;
    }
    // LCOV_EXCL_START
    auto index = CompilerCangjieProject::GetInstance()->GetIndex();
    if (!index) {
        return;
    }

    auto id = hierarchyItem.symbolId;
    std::unordered_set<lsp::SymbolID> subTypeIds;

    lsp::RelationsRequest relationReq{id, lsp::RelationKind::BASE_OF};
    index->Relations(relationReq, [&relationReq, &subTypeIds](const lsp::Relation &spo) {
        // Subject    BASE OF    Object
        // ^                     ^
        // SuperType               SubType
        std::cerr << "relationReq:" << relationReq.id << ", " << static_cast<uint32_t>(relationReq.predicate) << "\n";
        if (spo.subject == relationReq.id && spo.predicate == relationReq.predicate) {
            subTypeIds.emplace(spo.object);
        }
    });

    lsp::RelationsRequest extendReq{id, lsp::RelationKind::EXTEND};
    index->Relations(extendReq, [&extendReq, &subTypeIds](const lsp::Relation &spo) {
        // Subject    EXTEND    Object
        // ^                    ^
        // SuperType              SubType
        if (spo.subject == extendReq.id && spo.predicate == extendReq.predicate) {
            subTypeIds.emplace(spo.object);
        }
    });

    lsp::LookupRequest lookupReq{subTypeIds};
    index->Lookup(lookupReq, [&results](const lsp::Symbol &sym) {
        TypeHierarchyItem item;
        item.uri.file = URI::URIFromAbsolutePath(sym.location.fileUri).ToString();
        auto it = AST2Symbol.find(sym.kind);
        if (it != AST2Symbol.end()) {
            item.kind = AST2Symbol.find(sym.kind)->second;
        }
        item.name = sym.name;
        auto range = TransformFromChar2IDE({sym.location.begin, sym.location.end});
        item.selectionRange = item.range = range;
        item.isKernel = false;
        item.symbolId = sym.id;
        results.insert(item);
    });
    // LCOV_EXCL_STOP
}
} // namespace ark
