// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#include "FindDeclUsage.cpp"
#include <unordered_set>

using namespace ark;
using namespace Cangjie::AST;

// CheckTypeEqual test
TEST(FindDeclUsageTest, CheckTypeEqual_SameBasicTypes) {
    // Create two identical basic types
    auto srcType = new PrimitiveTy(TypeKind::TYPE_INT32);

    auto targetType = new PrimitiveTy(TypeKind::TYPE_INT32);

    EXPECT_TRUE(CheckTypeEqual(*srcType, *targetType));
}

TEST(FindDeclUsageTest, CheckTypeEqual_DifferentBasicTypes) {
    // Create two different basic types
    auto srcType = new PrimitiveTy(TypeKind::TYPE_INT32);;

    auto targetType = new PrimitiveTy(TypeKind::TYPE_INT64);;

    EXPECT_FALSE(CheckTypeEqual(*srcType, *targetType));
}

TEST(FindDeclUsageTest, CheckTypeEqual_ArrayTypesWithDifferentDims) {
    // Create two array types with different dimensions
    auto elemTy= new PrimitiveTy(TypeKind::TYPE_INT32);
    auto srcArrayTy = std::make_unique<ArrayTy>(elemTy, 1);
    auto targetArrayTy = std::make_unique<ArrayTy>(elemTy, 2);

    EXPECT_FALSE(CheckTypeEqual(*srcArrayTy, *targetArrayTy));
}

TEST(FindDeclUsageTest, CheckTypeEqual_ArrayTypesWithSameDims) {
    // Create two array types with same dimensions
    auto elemTy= new PrimitiveTy(TypeKind::TYPE_INT32);
    auto srcArrayTy = std::make_unique<ArrayTy>(elemTy, 1);
    auto targetArrayTy = std::make_unique<ArrayTy>(elemTy, 1);

    EXPECT_TRUE(CheckTypeEqual(*srcArrayTy, *targetArrayTy));
}

// CheckParamListEqual test
TEST(FindDeclUsageTest, CheckParamListEqual_SameParamLists) {
    // Create two identical parameter lists
    auto srcList = new FuncParamList();
    auto targetList = new FuncParamList();

    // Add identical parameters
    auto param1 = new FuncParam();
    param1->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});

    auto param2 = new FuncParam();
    param2->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});

    srcList->params.emplace_back(param1);
    targetList->params.emplace_back(param2);

    EXPECT_TRUE(CheckParamListEqual(*srcList, *targetList));
}

TEST(FindDeclUsageTest, CheckParamListEqual_DifferentParamCount) {
    // Create two parameter lists with different parameter counts
    auto srcList = new FuncParamList();
    auto targetList = new FuncParamList();

    auto param1 = new FuncParam();
    param1->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});

    auto param2 = new FuncParam();
    param2->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});

    auto param3 = new FuncParam();
    param3->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});

    srcList->params.emplace_back(param1);
    targetList->params.emplace_back(param2);
    targetList->params.emplace_back(param3);

    EXPECT_FALSE(CheckParamListEqual(*srcList, *targetList));
}

// CheckFunctionEqual test
TEST(FindDeclUsageTest, CheckFunctionEqual_BothFunctionsNullBody) {
    // Create two function declarations without function bodies
    FuncDecl srcFunc;
    FuncDecl targetFunc;

    // No function body should return false
    EXPECT_FALSE(CheckFunctionEqual(srcFunc, targetFunc));
}

TEST(FindDeclUsageTest, CheckFunctionEqual_DifferentParamListCount) {
    // Create two function declarations with different parameter list counts
    FuncDecl srcFunc;
    FuncDecl targetFunc;

    srcFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    targetFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());

    // Add different parameter list counts
    auto paramList1 = Ptr<FuncParamList>(new FuncParamList());
    auto paramList2 = Ptr<FuncParamList>(new FuncParamList());
    auto paramList3 = Ptr<FuncParamList>(new FuncParamList());

    srcFunc.funcBody->paramLists.emplace_back(paramList1);
    targetFunc.funcBody->paramLists.emplace_back(paramList2);
    targetFunc.funcBody->paramLists.emplace_back(paramList3);

    EXPECT_FALSE(CheckFunctionEqual(srcFunc, targetFunc));
}

// GetDefinedDecl test
TEST(FindDeclUsageTest, GetDefinedDecl_FuncDeclWithPropDecl) {
    // Create function declaration with propDecl
    FuncDecl funcDecl;
    auto propDecl = Ptr<PropDecl>(new PropDecl());
    funcDecl.propDecl = propDecl;

    auto result = GetDefinedDecl(Ptr<const Decl>(&funcDecl));
    EXPECT_EQ(propDecl.get(), result.get());
}

TEST(FindDeclUsageTest, GetDefinedDecl_FuncDeclWithoutPropDecl) {
    // Create function declaration without propDecl
    FuncDecl funcDecl;

    auto result = GetDefinedDecl(Ptr<const Decl>(&funcDecl));
    EXPECT_EQ(&funcDecl, result.get());
}

// CheckDeclEqual test
TEST(FindDeclUsageTest, CheckDeclEqual_SameTypeDecls) {
    // Create two identical type declarations
    ClassDecl srcDecl;
    ClassDecl targetDecl;

    srcDecl.fullPackageName = "test.package";
    srcDecl.identifier = "TestClass";

    targetDecl.fullPackageName = "test.package";
    targetDecl.identifier = "TestClass";

    // Type declarations should return true
    EXPECT_TRUE(CheckDeclEqual(srcDecl, targetDecl));
}

TEST(FindDeclUsageTest, CheckDeclEqual_DifferentPackageNames) {
    // Create two declarations with different package names
    ClassDecl srcDecl;
    ClassDecl targetDecl;

    srcDecl.fullPackageName = "test.package1";
    srcDecl.identifier = "TestClass";

    targetDecl.fullPackageName = "test.package2";
    targetDecl.identifier = "TestClass";

    EXPECT_FALSE(CheckDeclEqual(srcDecl, targetDecl));
}

TEST(FindDeclUsageTest, CheckDeclEqual_DifferentIdentifiers) {
    // Create two declarations with different identifiers
    ClassDecl srcDecl;
    ClassDecl targetDecl;

    srcDecl.fullPackageName = "test.package";
    srcDecl.identifier = "TestClass1";

    targetDecl.fullPackageName = "test.package";
    targetDecl.identifier = "TestClass2";

    EXPECT_FALSE(CheckDeclEqual(srcDecl, targetDecl));
}

TEST(FindDeclUsageTest, CheckDeclEqual_NonFunctionDeclsSameContext) {
    // Create two non-function declarations with same context
    VarDecl srcDecl;
    VarDecl targetDecl;

    srcDecl.fullPackageName = "test.package";
    srcDecl.identifier = "testVar";

    targetDecl.fullPackageName = "test.package";
    targetDecl.identifier = "testVar";

    EXPECT_TRUE(CheckDeclEqual(srcDecl, targetDecl));
}

// GetRealNode test
TEST(FindDeclUsageTest, GetRealNode_ExprWithSourceExpr) {
    // Create expression with sourceExpr
    auto expr = Ptr<RefExpr>(new RefExpr());
    auto sourceExpr = Ptr<RefExpr>(new RefExpr());
    expr->sourceExpr = sourceExpr;

    auto result = GetRealNode(expr);
    EXPECT_EQ(sourceExpr.get(), result.get());
}

TEST(FindDeclUsageTest, GetRealNode_MemberAccessWithBuiltinOperator) {
    // Create member access expression with builtin operator
    auto ma = Ptr<MemberAccess>(new MemberAccess());
    // Assume "+" is one of the builtin operators
    ma->field = "+";

    auto callExpr = Ptr<CallExpr>(new CallExpr());
    auto sourceExpr = Ptr<RefExpr>(new RefExpr());
    callExpr->sourceExpr = sourceExpr;
    ma->callOrPattern = callExpr;

    auto result = GetRealNode(ma);
    EXPECT_EQ(sourceExpr.get(), result.get());
}

TEST(FindDeclUsageTest, GetRealNode_NormalNode) {
    // Create normal node
    auto node = Ptr<Decl>();

    auto result = GetRealNode(node);
    EXPECT_EQ(node.get(), result.get());
}

// checkMacroFunc test
TEST(FindDeclUsageTest, CheckMacroFunc_ValidMacroFunction) {
    // Create valid macro function
    Decl decl;
    auto target = Ptr<FuncDecl>(new FuncDecl());

    decl.isInMacroCall = true;
    decl.SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_INT32)));
    decl.identifier = "testFunc";

    target->SetTy(decl.GetTy()); // Same type
    target->identifier = "testFunc";

    EXPECT_FALSE(checkMacroFunc(decl, target));
}

TEST(FindDeclUsageTest, CheckMacroFunc_NotInMacroCall) {
    // Create non-macro function
    Decl decl;
    auto target = Ptr<FuncDecl>(new FuncDecl());

    decl.isInMacroCall = false; // Not in macro call
    decl.SetTy(Ptr<Ty>());
    decl.identifier = "testFunc";

    target->SetTy(decl.GetTy());
    target->identifier = "testFunc";

    EXPECT_FALSE(checkMacroFunc(decl, target));
}

TEST(FindDeclUsageTest, CheckMacroFunc_DifferentIdentifiers) {
    // Create macro function with different identifiers
    Decl decl;
    auto target = Ptr<FuncDecl>(new FuncDecl());

    decl.isInMacroCall = true;
    decl.SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_INT32)));
    decl.identifier = "testFunc1";

    target->SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_INT32)));
    target->identifier = "testFunc2"; // Different identifier

    EXPECT_FALSE(checkMacroFunc(decl, target));
}

// FindNamedFuncParamUsage test
TEST(FindDeclUsageTest, FindNamedFuncParamUsage_NotNamedParam) {
    // Create non-named parameter
    FuncParam fp;
    fp.isNamedParam = false; // Non-named parameter

    Node root;
    auto result = FindNamedFuncParamUsage(fp, root);

    // Should directly return empty result set
    EXPECT_TRUE(result.empty());
}

TEST(FindDeclUsageTest, FindNamedFuncParamUsage_NoOuterDecl) {
    // Create named parameter without outer declaration
    FuncParam fp;
    fp.isNamedParam = true;
    fp.outerDecl = nullptr; // No outer declaration

    Node root;
    auto result = FindNamedFuncParamUsage(fp, root);

    // Should directly return empty result set
    EXPECT_TRUE(result.empty());
}

TEST(FindDeclUsageTest, FindNamedFuncParamUsage_OuterDeclNotFunc) {
    // Create named parameter with non-function outer declaration
    FuncParam fp;
    fp.isNamedParam = true;
    fp.outerDecl = Ptr<VarDecl>(); // Outer declaration is variable declaration

    Node root;
    auto result = FindNamedFuncParamUsage(fp, root);

    // Should directly return empty result set
    EXPECT_TRUE(result.empty());
}

// FindDeclUsage test
TEST(FindDeclUsageTest, FindDeclUsage_FuncParamDecl) {
    // Create function parameter declaration
    FuncParam fp;
    fp.isNamedParam = true;

    Node root;
    auto result = FindDeclUsage(fp, root, false);

    // Should call FindNamedFuncParamUsage
    EXPECT_TRUE(result.empty()); // Should be empty in this simple test
}

TEST(FindDeclUsageTest, FindDeclUsage_NormalDecl) {
    // Create normal declaration
    ClassDecl decl;
    decl.identifier = "TestClass";

    Node root;
    auto result = FindDeclUsage(decl, root, false);

    // Should call FindUsage
    EXPECT_TRUE(result.empty()); // Should be empty in this simple test
}

// CheckTypeEqual additional tests
TEST(FindDeclUsageTest, CheckTypeEqual_DifferentTypeArgCount) {
    // Create types with different type argument counts
    auto srcType = new PrimitiveTy(TypeKind::TYPE_INT32);
    auto targetType = new PrimitiveTy(TypeKind::TYPE_INT32);

    // Add different number of type arguments
    srcType->typeArgs.emplace_back(new PrimitiveTy(TypeKind::TYPE_INT32));

    EXPECT_FALSE(CheckTypeEqual(*srcType, *targetType));
}

TEST(FindDeclUsageTest, CheckTypeEqual_OneNullTypeArg) {
    // Create types where one has null type argument
    auto srcType = new PrimitiveTy(TypeKind::TYPE_INT32);
    auto targetType = new PrimitiveTy(TypeKind::TYPE_INT32);

    srcType->typeArgs.emplace_back(nullptr);
    targetType->typeArgs.emplace_back(new PrimitiveTy(TypeKind::TYPE_INT32));

    EXPECT_FALSE(CheckTypeEqual(*srcType, *targetType));
}

TEST(FindDeclUsageTest, CheckTypeEqual_FuncTypeInvalidCast) {
    // Create function types where dynamic cast fails
    auto srcType = new PrimitiveTy(TypeKind::TYPE_FUNC);
    auto targetType = new PrimitiveTy(TypeKind::TYPE_FUNC);

    // PrimitiveTy cannot be cast to FuncTy
    EXPECT_FALSE(CheckTypeEqual(*srcType, *targetType));
}

// CheckParamListEqual additional tests
TEST(FindDeclUsageTest, CheckParamListEqual_NullParam) {
    // Create parameter lists with null parameters
    auto srcList = new FuncParamList();
    auto targetList = new FuncParamList();

    srcList->params.emplace_back(nullptr);
    targetList->params.emplace_back(new FuncParam());

    EXPECT_FALSE(CheckParamListEqual(*srcList, *targetList));
}

TEST(FindDeclUsageTest, CheckParamListEqual_NullParamType) {
    // Create parameter lists with parameters having null types
    auto srcList = new FuncParamList();
    auto targetList = new FuncParamList();

    auto srcParam = new FuncParam();
    auto targetParam = new FuncParam();

    srcParam->SetTy(ModalTy{});
    targetParam->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});

    srcList->params.emplace_back(srcParam);
    targetList->params.emplace_back(targetParam);

    EXPECT_FALSE(CheckParamListEqual(*srcList, *targetList));
}

TEST(FindDeclUsageTest, CheckParamListEqual_DifferentParamTypes) {
    // Create parameter lists with different parameter types
    auto srcList = new FuncParamList();
    auto targetList = new FuncParamList();

    auto srcParam = new FuncParam();
    auto targetParam = new FuncParam();

    srcParam->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    targetParam->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT64)}});

    srcList->params.emplace_back(srcParam);
    targetList->params.emplace_back(targetParam);

    EXPECT_FALSE(CheckParamListEqual(*srcList, *targetList));
}

// CheckFunctionEqual additional tests
TEST(FindDeclUsageTest, CheckFunctionEqual_DifferentParamLists) {
    // Create functions with different parameter lists
    FuncDecl srcFunc;
    FuncDecl targetFunc;

    srcFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    targetFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());

    auto srcParamList = Ptr<FuncParamList>(new FuncParamList());
    auto targetParamList = Ptr<FuncParamList>(new FuncParamList());

    // Add different parameters to make lists unequal
    auto srcParam = new FuncParam();
    auto targetParam = new FuncParam();

    srcParam->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    targetParam->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT64)}});

    srcParamList->params.emplace_back(srcParam);
    targetParamList->params.emplace_back(targetParam);

    srcFunc.funcBody->paramLists.emplace_back(srcParamList);
    targetFunc.funcBody->paramLists.emplace_back(targetParamList);

    EXPECT_FALSE(CheckFunctionEqual(srcFunc, targetFunc));
}

// CheckDeclEqual additional tests
TEST(FindDeclUsageTest, CheckDeclEqual_DifferentASTKind) {
    // Create declarations with different AST kinds
    ClassDecl srcDecl;
    VarDecl targetDecl;

    srcDecl.fullPackageName = "test.package";
    srcDecl.identifier = "test";
    targetDecl.fullPackageName = "test.package";
    targetDecl.identifier = "test";

    EXPECT_FALSE(CheckDeclEqual(srcDecl, targetDecl));
}

TEST(FindDeclUsageTest, CheckDeclEqual_FuncDeclDifferentOuter) {
    // Create function declarations with different outer contexts
    FuncDecl srcFunc;
    FuncDecl targetFunc;

    srcFunc.fullPackageName = "test.package";
    srcFunc.identifier = "testFunc";
    targetFunc.fullPackageName = "test.package";
    targetFunc.identifier = "testFunc";

    // Create different outer declarations
    ClassDecl srcOuter;
    ClassDecl targetOuter;

    srcOuter.identifier = "Class1";
    targetOuter.identifier = "Class2";

    srcFunc.outerDecl = Ptr<Decl>(&srcOuter);
    targetFunc.outerDecl = Ptr<Decl>(&targetOuter);

    // Functions should be different due to different outer contexts
    EXPECT_FALSE(CheckDeclEqual(srcFunc, targetFunc));
}

TEST(FindDeclUsageTest, CheckDeclEqual_FuncDeclInvalidCast) {
    // Test function declaration comparison with invalid casts
    FuncDecl srcFunc;
    ClassDecl targetDecl; // Wrong type

    srcFunc.fullPackageName = "test.package";
    srcFunc.identifier = "test";
    targetDecl.fullPackageName = "test.package";
    targetDecl.identifier = "test";

    EXPECT_FALSE(CheckDeclEqual(srcFunc, targetDecl));
}

// GetRealNode additional tests
TEST(FindDeclUsageTest, GetRealNode_MemberAccessWithoutBuiltinOperator) {
    // Create member access without builtin operator
    auto ma = Ptr<MemberAccess>(new MemberAccess());
    ma->field = "normalField"; // Not a builtin operator

    auto result = GetRealNode(ma);
    EXPECT_EQ(ma.get(), result.get());
}

TEST(FindDeclUsageTest, GetRealNode_MemberAccessWithNullCall) {
    // Create member access with null callOrPattern
    auto ma = Ptr<MemberAccess>(new MemberAccess());
    ma->field = "+"; // Builtin operator
    ma->callOrPattern = nullptr;

    auto result = GetRealNode(ma);
    EXPECT_EQ(ma.get(), result.get());
}

TEST(FindDeclUsageTest, GetRealNode_MemberAccessCallWithoutSource) {
    // Create member access with call expression without source
    auto ma = Ptr<MemberAccess>(new MemberAccess());
    ma->field = "+"; // Builtin operator

    auto callExpr = Ptr<CallExpr>(new CallExpr());
    callExpr->sourceExpr = nullptr; // No source expression
    ma->callOrPattern = callExpr;

    auto result = GetRealNode(ma);
    EXPECT_EQ(ma.get(), result.get());
}

// checkMacroFunc additional tests
TEST(FindDeclUsageTest, CheckMacroFunc_NullTarget) {
    // Test checkMacroFunc with null target
    Decl decl;
    decl.isInMacroCall = true;
    decl.SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_FUNC)));
    decl.identifier = "testFunc";

    EXPECT_FALSE(checkMacroFunc(decl, nullptr));
}

TEST(FindDeclUsageTest, CheckMacroFunc_DifferentTypes) {
    // Test checkMacroFunc with different types
    Decl decl;
    auto target = Ptr<FuncDecl>(new FuncDecl());

    decl.isInMacroCall = true;
    decl.SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_INT32)));
    target->SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_INT64)));
    decl.identifier = "testFunc";
    target->identifier = "testFunc";

    EXPECT_FALSE(checkMacroFunc(decl, target));
}

TEST(FindDeclUsageTest, CheckMacroFunc_NonFunctionType) {
    // Test checkMacroFunc with non-function type
    Decl decl;
    auto target = Ptr<FuncDecl>(new FuncDecl());

    decl.isInMacroCall = true;
    decl.SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_INT32))); // Not function type
    target->SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_INT32)));
    decl.identifier = "testFunc";
    target->identifier = "testFunc";

    EXPECT_FALSE(checkMacroFunc(decl, target));
}

// FindNamedFuncParamUsage additional tests
TEST(FindDeclUsageTest, FindNamedFuncParamUsage_ValidCase) {
    // Test valid named parameter usage finding
    FuncParam fp;
    fp.isNamedParam = true;
    fp.identifier = "testParam";

    // Create function declaration as outer
    auto funcDecl = Ptr<FuncDecl>(new FuncDecl());
    fp.outerDecl = funcDecl;

    Node root;

    // This should exercise the full logic path
    auto result = FindNamedFuncParamUsage(fp, root);
    EXPECT_TRUE(result.empty()); // Empty in simple test
}

// FindUsage and FindDeclUsage additional tests
TEST(FindDeclUsageTest, FindUsage_WithRenameAndAliasTarget) {
    // Test FindUsage with rename and alias target
    ClassDecl decl;
    decl.identifier = "TestClass";

    Node root;

    // Test with isRename = true
    auto result = FindUsage(decl, root, true);
    EXPECT_TRUE(result.empty());
}

TEST(FindDeclUsageTest, FindDeclUsage_WithRename) {
    // Test FindDeclUsage with rename flag
    ClassDecl decl;
    decl.identifier = "TestClass";

    Node root;

    auto result = FindDeclUsage(decl, root, true);
    EXPECT_TRUE(result.empty());
}

namespace {
struct FakeFuncTy : Ty {
    FakeFuncTy() : Ty(TypeKind::TYPE_FUNC) {}
    std::string String() const override { return "FakeFuncTy"; }
};
} // namespace

TEST(FindDeclUsageTest, CheckTypeEqual_FuncTypeIsCAndEqualCases)
{
    FuncTy srcTy({}, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}}, {false, false, false, false});
    FuncTy targetTySame({}, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}}, {false, false, false, false});
    FuncTy targetTyC({}, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}}, {true, false, false, false});
    EXPECT_TRUE(CheckTypeEqual(srcTy, targetTySame));
    EXPECT_FALSE(CheckTypeEqual(srcTy, targetTyC));
    EXPECT_FALSE(CheckTypeEqual(targetTyC, targetTySame));

    FakeFuncTy fakeFunc;
    EXPECT_FALSE(CheckTypeEqual(fakeFunc, srcTy));
    EXPECT_FALSE(CheckTypeEqual(srcTy, fakeFunc));
    EXPECT_FALSE(CheckTypeEqual(fakeFunc, fakeFunc));
}

TEST(FindDeclUsageTest, CheckTypeEqual_ClassTyDeclCases)
{
    ClassDecl srcClass;
    ClassDecl targetClass;
    srcClass.fullPackageName = "pkg";
    srcClass.identifier = "C";
    targetClass.fullPackageName = "pkg";
    targetClass.identifier = "C";
    ClassTy srcTy("C", srcClass, {});
    ClassTy targetTy("C", targetClass, {});
    EXPECT_TRUE(CheckTypeEqual(srcTy, targetTy));

    targetClass.identifier = "D";
    EXPECT_FALSE(CheckTypeEqual(srcTy, targetTy));
}

TEST(FindDeclUsageTest, CheckTypeEqual_MissingAliasDecl)
{
    // Unlike ClassTy, TypeAliasTy has a mutable declaration pointer.
    TypeAliasDecl alias;
    TypeAliasTy withDecl("Alias", alias, {});
    TypeAliasTy missingDecl("Alias", alias, {});
    TypeAliasTy otherMissing("Alias", alias, {});
    missingDecl.declPtr = nullptr;
    otherMissing.declPtr = nullptr;

    EXPECT_FALSE(CheckTypeEqual(withDecl, missingDecl));
    EXPECT_FALSE(CheckTypeEqual(missingDecl, withDecl));
    EXPECT_TRUE(CheckTypeEqual(missingDecl, otherMissing));
}

TEST(FindDeclUsageTest, CheckDeclEqual_ExtendDeclScenarios)
{
    auto makeExtend = [](const std::string &pkg, const std::string &name) {
        auto ext = OwnedPtr<ExtendDecl>(new ExtendDecl());
        ext->fullPackageName = pkg;
        ext->identifier = name;
        auto ref = OwnedPtr<RefType>(new RefType());
        ref->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
        ext->extendedType = std::move(ref);
        return ext;
    };
    auto src = makeExtend("pkg", "E");
    auto target = makeExtend("pkg", "E");
    EXPECT_TRUE(CheckDeclEqual(*src, *target));

    auto targetRef = makeExtend("pkg", "E");
    targetRef->extendedType->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT64)}});
    EXPECT_FALSE(CheckDeclEqual(*src, *targetRef));

    auto noSrcType = OwnedPtr<ExtendDecl>(new ExtendDecl());
    noSrcType->fullPackageName = "pkg";
    noSrcType->identifier = "E";
    EXPECT_FALSE(CheckDeclEqual(*noSrcType, *target));

    auto noSrcTy = makeExtend("pkg", "E");
    noSrcTy->extendedType->SetTy(ModalTy{});
    EXPECT_FALSE(CheckDeclEqual(*noSrcTy, *target));

    auto noTargetType = OwnedPtr<ExtendDecl>(new ExtendDecl());
    noTargetType->fullPackageName = "pkg";
    noTargetType->identifier = "E";
    EXPECT_FALSE(CheckDeclEqual(*src, *noTargetType));

    auto noTargetTy = makeExtend("pkg", "E");
    noTargetTy->extendedType->SetTy(ModalTy{});
    EXPECT_FALSE(CheckDeclEqual(*src, *noTargetTy));
}

TEST(FindDeclUsageTest, CheckDeclEqual_OuterContextScenarios)
{
    ClassDecl outer1;
    ClassDecl outer2;
    outer1.fullPackageName = "pkg";
    outer1.identifier = "A";
    outer2.fullPackageName = "pkg";
    outer2.identifier = "B";

    VarDecl srcVar;
    VarDecl targetVar;
    srcVar.fullPackageName = "pkg";
    srcVar.identifier = "x";
    targetVar.fullPackageName = "pkg";
    targetVar.identifier = "x";
    srcVar.outerDecl = Ptr<Decl>(&outer1);
    targetVar.outerDecl = Ptr<Decl>(&outer1);
    EXPECT_TRUE(CheckDeclEqual(srcVar, targetVar));

    targetVar.outerDecl = Ptr<Decl>(&outer2);
    EXPECT_FALSE(CheckDeclEqual(srcVar, targetVar));

    targetVar.outerDecl = nullptr;
    EXPECT_FALSE(CheckDeclEqual(srcVar, targetVar));
    EXPECT_FALSE(CheckDeclEqual(targetVar, srcVar));
}

TEST(FindDeclUsageTest, CheckDeclEqual_FuncWithEqualOuterAndBody)
{
    ClassDecl outer;
    outer.fullPackageName = "pkg";
    outer.identifier = "A";
    FuncDecl srcFunc;
    FuncDecl targetFunc;
    srcFunc.fullPackageName = "pkg";
    srcFunc.identifier = "f";
    targetFunc.fullPackageName = "pkg";
    targetFunc.identifier = "f";
    srcFunc.outerDecl = Ptr<Decl>(&outer);
    targetFunc.outerDecl = Ptr<Decl>(&outer);
    srcFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    targetFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    srcFunc.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(new FuncParamList()));
    targetFunc.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(new FuncParamList()));
    EXPECT_TRUE(CheckDeclEqual(srcFunc, targetFunc));

    targetFunc.funcBody->paramLists[0] = OwnedPtr<FuncParamList>(new FuncParamList());
    targetFunc.funcBody->paramLists[0]->params.emplace_back(OwnedPtr<FuncParam>(new FuncParam()));
    EXPECT_FALSE(CheckDeclEqual(srcFunc, targetFunc));
}

TEST(FindDeclUsageTest, CheckFunctionAndParamEmptyScenarios)
{
    FuncDecl withBody;
    FuncDecl noBody;
    withBody.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    EXPECT_FALSE(CheckFunctionEqual(withBody, noBody));
    EXPECT_FALSE(CheckFunctionEqual(noBody, withBody));

    FuncDecl otherBody;
    otherBody.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    EXPECT_TRUE(CheckFunctionEqual(withBody, otherBody));

    FuncParamList emptyList;
    EXPECT_TRUE(CheckParamListEqual(emptyList, emptyList));
}

TEST(FindDeclUsageTest, GetDefinedDecl_PropDeclActual)
{
    FuncDecl funcDecl;
    PropDecl propDecl;
    funcDecl.propDecl = Ptr<PropDecl>(&propDecl);
    EXPECT_EQ(GetDefinedDecl(Ptr<const Decl>(&funcDecl)), Ptr<const Decl>(&propDecl));

    FuncDecl noPropFunc;
    EXPECT_EQ(GetDefinedDecl(Ptr<const Decl>(&noPropFunc)), Ptr<const Decl>(&noPropFunc));
}
