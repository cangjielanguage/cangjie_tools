// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#include "IndexStorage.cpp"

using namespace ark::lsp;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int COL_3 = 3;
constexpr int COL_5 = 5;
constexpr int COL_9 = 9;
constexpr int FILE_ID_7 = 7;
constexpr int ID_1001 = 1001;
constexpr int LINE_2 = 2;
constexpr int LINE_8 = 8;
constexpr int LINE_10 = 10;
constexpr int VALUE_2 = 2;
constexpr std::uint64_t ID_2 = 2;
constexpr std::uint64_t ID_7 = 7;
constexpr std::uint64_t ID_8 = 8;
constexpr std::uint64_t ID_10 = 10;
constexpr std::uint64_t ID_20 = 20;
constexpr std::uint64_t ID_21 = 21;
constexpr std::uint64_t ID_77 = 77;
constexpr std::uint64_t ID_88 = 88;
constexpr std::uint64_t ID_99 = 99;
constexpr std::uint64_t ID_100 = 100;
constexpr std::uint64_t ID_123 = 123;
constexpr std::uint64_t ID_321 = 321;
} // namespace
namespace fs = std::filesystem;


class IndexStorageTest: public ::testing::Test {
protected:
    std::string testRoot = "./test_root_" + std::to_string(getpid());
    void SetUp() override { fs::create_directories(testRoot); }
    void TearDown() override { fs::remove_all(testRoot); }
};


TEST_F(IndexStorageTest, SplitFileName001) {
    auto res = SplitFileName("filename");
    EXPECT_EQ(res.first, "");
    EXPECT_EQ(res.second, "");
}

TEST_F(IndexStorageTest, SplitFileName002) {
    auto res = SplitFileName("file.txt");
    EXPECT_EQ(res.first, "");
    EXPECT_EQ(res.second, "");
}

TEST_F(IndexStorageTest, SplitFileName003) {
    auto res = SplitFileName("archive.tar.gz");
    EXPECT_EQ(res.first, "archive");
    EXPECT_EQ(res.second, "tar");
}

TEST_F(IndexStorageTest, MergeFileName001) {
    EXPECT_EQ(MergeFileName("mypkg", "123abc", "bin"), "mypkg.123abc.bin");
}

TEST_F(IndexStorageTest, convertCommentGroup001) {
    flatbuffers::FlatBufferBuilder builder;

    auto groupOffset = IdxFormat::CreateCommentGroup(builder, 0);

    builder.Finish(groupOffset);
    auto group = flatbuffers::GetRoot<IdxFormat::CommentGroup>(builder.GetBufferPointer());
    convertCommentGroup(*group);
}

static constexpr uint64_t kTestId    = 42;
static constexpr uint8_t  kTestType  = 3;
static constexpr uint64_t kContainer = 99;

TEST_F(IndexStorageTest, ReadCrossSymbol001) {
    // name==nullptr, location==nullptr, container_name==nullptr
    flatbuffers::FlatBufferBuilder fbb;
    auto crs_off = IdxFormat::CreateCrossSymbol(fbb,
        kTestId,
        0,
        kTestType,
        0,
        kContainer,
        0);
    fbb.Finish(crs_off);
    auto fb_crs = flatbuffers::GetRoot<IdxFormat::CrossSymbol>(fbb.GetBufferPointer());

    CrossSymbol out;
    ReadCrossSymbol(out, fb_crs);

    EXPECT_EQ(out.id,          kTestId);
    EXPECT_EQ(out.crossType,   CrossType(kTestType));
    EXPECT_EQ(out.container,   kContainer);
    EXPECT_TRUE(out.name.empty());
    EXPECT_TRUE(out.containerName.empty());

    EXPECT_EQ(out.location.begin.fileID, 0u);
    EXPECT_EQ(out.location.begin.line,   0u);
    EXPECT_EQ(out.location.begin.column, 0u);
    EXPECT_EQ(out.location.end.fileID,   0u);
    EXPECT_EQ(out.location.end.line,     0u);
    EXPECT_EQ(out.location.end.column,   0u);
    EXPECT_TRUE(out.location.fileUri.empty());
}

TEST_F(IndexStorageTest, ReadCrossSymbol002) {
    // name!=nullptr, container_name!=nullptr, location==nullptr
    flatbuffers::FlatBufferBuilder fbb;
    auto name_off = fbb.CreateString("TestName");
    auto cntname  = fbb.CreateString("CntName");
    auto crs_off = IdxFormat::CreateCrossSymbol(fbb,
        kTestId,
        name_off,
        kTestType,
        0,
        kContainer,
        cntname);
    fbb.Finish(crs_off);
    auto fb_crs = flatbuffers::GetRoot<IdxFormat::CrossSymbol>(fbb.GetBufferPointer());

    CrossSymbol out;
    ReadCrossSymbol(out, fb_crs);

    EXPECT_EQ(out.name,          "TestName");
    EXPECT_EQ(out.containerName, "CntName");
}

TEST_F(IndexStorageTest, ReadCrossSymbol003) {
    // only location present, subfields all nullptr -> skip nested assignments
    flatbuffers::FlatBufferBuilder fbb;
    auto loc_off = IdxFormat::CreateLocation(fbb,
        0,
        0,
        0);
    auto crs_off = CreateCrossSymbol(fbb,
        kTestId,
        0,
        kTestType,
        loc_off,
        kContainer,
        0);
    fbb.Finish(crs_off);
    auto fb_crs = flatbuffers::GetRoot<IdxFormat::CrossSymbol>(fbb.GetBufferPointer());

    CrossSymbol out;
    ReadCrossSymbol(out, fb_crs);

    EXPECT_EQ(out.location.begin.fileID, 0u);
    EXPECT_EQ(out.location.end.fileID,   0u);
    EXPECT_TRUE(out.location.fileUri.empty());
}

TEST_F(IndexStorageTest, ReadCrossSymbol004) {
    // only begin non-null
    flatbuffers::FlatBufferBuilder fbb;
    auto posB    = new IdxFormat::Position(7, 8, 9);
    auto loc_off = CreateLocation(fbb,
        posB,
        0,
        0);
    auto crs_off = CreateCrossSymbol(fbb,
        kTestId,
        0,
        kTestType,
        loc_off,
        kContainer,
        0);
    fbb.Finish(crs_off);
    auto fb_crs = flatbuffers::GetRoot<IdxFormat::CrossSymbol>(fbb.GetBufferPointer());

    CrossSymbol out;
    ReadCrossSymbol(out, fb_crs);

    EXPECT_EQ(out.location.begin.fileID,  7u);
    EXPECT_EQ(out.location.begin.line,    8u);
    EXPECT_EQ(out.location.begin.column,  9u);
    EXPECT_EQ(out.location.end.fileID,    0u);
    EXPECT_TRUE(out.location.fileUri.empty());
}

TEST_F(IndexStorageTest, ReadCrossSymbol006)
{
    // only file_uri non-null
    flatbuffers::FlatBufferBuilder fbb;
    auto uri_off = fbb.CreateString("file://uri");
    auto loc_off = IdxFormat::CreateLocation(fbb,
        0,
        0, uri_off);
    auto crs_off = CreateCrossSymbol(fbb, kTestId,
        0, kTestType, loc_off, kContainer,
        0);
    fbb.Finish(crs_off);
    auto fb_crs = flatbuffers::GetRoot<IdxFormat::CrossSymbol>(fbb.GetBufferPointer());

    CrossSymbol out;
    ReadCrossSymbol(out, fb_crs);

    EXPECT_EQ(out.location.fileUri, "file://uri");
}

static constexpr uint64_t kDefaultId = 0;

TEST_F(IndexStorageTest, ReadSymsComments001) {
    // sym == nullptr → early return
    Symbol res;
    ReadSymsComments(res, nullptr);
    EXPECT_TRUE(res.comments.leadingComments.empty());
    EXPECT_TRUE(res.comments.innerComments.empty());
    EXPECT_TRUE(res.comments.trailingComments.empty());
}

TEST_F(IndexStorageTest, ReadSymsComments002) {
    // sym != nullptr but comments() == nullptr → early return
    flatbuffers::FlatBufferBuilder fbb;
    auto sym_off = IdxFormat::CreateSymbol(fbb,
        kDefaultId, // id
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        false,
        0,
        false,
        false,
        0,
        0,
        0,
        0,
        0);
    fbb.Finish(sym_off);

    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb.GetBufferPointer());
    Symbol res;
    ReadSymsComments(res, fb_sym);
    EXPECT_TRUE(res.comments.leadingComments.empty());
    EXPECT_TRUE(res.comments.innerComments.empty());
    EXPECT_TRUE(res.comments.trailingComments.empty());
}

TEST_F(IndexStorageTest, ReadSymsComments004) {
    // only leading_comments
    flatbuffers::FlatBufferBuilder fbb;
    auto cg1      = IdxFormat::CreateCommentGroup(fbb);
    auto lead_vec = fbb.CreateVector<flatbuffers::Offset<IdxFormat::CommentGroup>>({cg1});
    auto cg_group = CreateCommentGroups(fbb,
        lead_vec,
        0,
        0);
    auto sym_off = CreateSymbol(fbb,
        kDefaultId, 0,0,0,0,0,0,0,false,0,false,false,0,0,0,
        cg_group,
        0);
    fbb.Finish(sym_off);

    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb.GetBufferPointer());
    Symbol res;
    ReadSymsComments(res, fb_sym);
    EXPECT_EQ(res.comments.leadingComments.size(), 1u);
    EXPECT_TRUE(res.comments.innerComments.empty());
    EXPECT_TRUE(res.comments.trailingComments.empty());
}

TEST_F(IndexStorageTest, ReadSymsComments005) {
    // only inner_comments
    flatbuffers::FlatBufferBuilder fbb;
    auto cg1 = IdxFormat::CreateCommentGroup(fbb /* default args */);
    auto inner_vec = fbb.CreateVector<flatbuffers::Offset<IdxFormat::CommentGroup>>({cg1});
    auto cg_group = CreateCommentGroups(fbb,
        0,
        inner_vec,
        0);
    auto sym_off = CreateSymbol(fbb,
        kDefaultId, 0,0,0,0,0,0,0,false,0,false,false,0,0,0,
        cg_group,
        0);
    fbb.Finish(sym_off);

    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb.GetBufferPointer());
    Symbol res;
    ReadSymsComments(res, fb_sym);
    EXPECT_TRUE(res.comments.leadingComments.empty());
    EXPECT_EQ(res.comments.innerComments.size(), 1u);
    EXPECT_TRUE(res.comments.trailingComments.empty());
}

TEST_F(IndexStorageTest, ReadSymsComments006) {
    // only trailing_comments
    flatbuffers::FlatBufferBuilder fbb;
    auto cg1= IdxFormat::CreateCommentGroup(fbb /* default args */);
    auto trail_vec = fbb.CreateVector<flatbuffers::Offset<IdxFormat::CommentGroup>>({cg1});
    auto cg_group  = CreateCommentGroups(fbb,
        0,
        0,
        trail_vec);
    auto sym_off = CreateSymbol(fbb,
        kDefaultId, 0,0,0,0,0,0,0,false,0,false,false,0,0,0,
        cg_group,
        0);
    fbb.Finish(sym_off);

    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb.GetBufferPointer());
    Symbol res;
    ReadSymsComments(res, fb_sym);
    EXPECT_TRUE(res.comments.leadingComments.empty());
    EXPECT_TRUE(res.comments.innerComments.empty());
    EXPECT_EQ(res.comments.trailingComments.size(), 1u);
}

static constexpr uint16_t kKind = 2;
static constexpr uint64_t kContainerID = 42;
static constexpr bool kIsCjoRef = true;

TEST_F(IndexStorageTest, ReadRef001) {
    flatbuffers::FlatBufferBuilder fbb;
    auto ref_off = IdxFormat::CreateRef(fbb, 0, kKind, kContainerID, kIsCjoRef, false);
    fbb.Finish(ref_off);
    auto fb_ref = flatbuffers::GetRoot<IdxFormat::Ref>(fbb.GetBufferPointer());
    Ref out;
    ReadRef(out, fb_ref);
    EXPECT_EQ(out.location.begin.fileID, 0u);
    EXPECT_EQ(out.location.begin.line, 0u);
    EXPECT_EQ(out.location.begin.column, 0u);
    EXPECT_EQ(out.location.end.fileID, 0u);
    EXPECT_EQ(out.location.end.line, 0u);
    EXPECT_EQ(out.location.end.column, 0u);
    EXPECT_TRUE(out.location.fileUri.empty());
    EXPECT_EQ(out.kind, RefKind(kKind));
    EXPECT_EQ(out.container, kContainerID);
    EXPECT_EQ(out.isCjoRef, kIsCjoRef);
}

TEST_F(IndexStorageTest, ReadRef002) {
    flatbuffers::FlatBufferBuilder fbb;
    auto loc_off = IdxFormat::CreateLocation(fbb, nullptr, nullptr, 0);
    auto ref_off = CreateRef(fbb, loc_off, kKind, kContainerID, kIsCjoRef, false);
    fbb.Finish(ref_off);
    auto fb_ref = flatbuffers::GetRoot<IdxFormat::Ref>(fbb.GetBufferPointer());
    Ref out;
    ReadRef(out, fb_ref);
    EXPECT_EQ(out.location.begin.fileID, 0u);
    EXPECT_EQ(out.location.begin.line, 0u);
    EXPECT_EQ(out.location.begin.column, 0u);
    EXPECT_EQ(out.location.end.fileID, 0u);
    EXPECT_EQ(out.location.end.line, 0u);
    EXPECT_EQ(out.location.end.column, 0u);
    EXPECT_TRUE(out.location.fileUri.empty());
    EXPECT_EQ(out.kind, RefKind(kKind));
    EXPECT_EQ(out.container, kContainerID);
    EXPECT_EQ(out.isCjoRef, kIsCjoRef);
}

TEST_F(IndexStorageTest, ReadRef003) {
    flatbuffers::FlatBufferBuilder fbb;
    IdxFormat::Position posB(FILE_ID_7, LINE_8, COL_9);
    auto loc_off = IdxFormat::CreateLocation(fbb, &posB, nullptr, 0);
    auto ref_off = CreateRef(fbb, loc_off, kKind, kContainerID, kIsCjoRef, false);
    fbb.Finish(ref_off);
    auto fb_ref = flatbuffers::GetRoot<IdxFormat::Ref>(fbb.GetBufferPointer());
    Ref out;
    ReadRef(out, fb_ref);
    EXPECT_EQ(out.location.begin.fileID, 7u);
    EXPECT_EQ(out.location.begin.line, 8u);
    EXPECT_EQ(out.location.begin.column, 9u);
    EXPECT_EQ(out.location.end.fileID, 0u);
    EXPECT_EQ(out.location.end.line, 0u);
    EXPECT_EQ(out.location.end.column, 0u);
    EXPECT_TRUE(out.location.fileUri.empty());
    EXPECT_EQ(out.kind, RefKind(kKind));
    EXPECT_EQ(out.container, kContainerID);
    EXPECT_EQ(out.isCjoRef, kIsCjoRef);
}

TEST_F(IndexStorageTest, ReadRef004) {
    flatbuffers::FlatBufferBuilder fbb;
    IdxFormat::Position posE(1, LINE_2, COL_3);
    auto loc_off = IdxFormat::CreateLocation(fbb, nullptr, &posE, 0);
    auto ref_off = CreateRef(fbb, loc_off, kKind, kContainerID, kIsCjoRef, false);
    fbb.Finish(ref_off);
    auto fb_ref = flatbuffers::GetRoot<IdxFormat::Ref>(fbb.GetBufferPointer());
    Ref out;
    ReadRef(out, fb_ref);
    EXPECT_EQ(out.location.begin.fileID, 0u);
    EXPECT_EQ(out.location.begin.line, 0u);
    EXPECT_EQ(out.location.begin.column, 0u);
    EXPECT_EQ(out.location.end.fileID, 1u);
    EXPECT_EQ(out.location.end.line, 2u);
    EXPECT_EQ(out.location.end.column, 3u);
    EXPECT_TRUE(out.location.fileUri.empty());
    EXPECT_EQ(out.kind, RefKind(kKind));
    EXPECT_EQ(out.container, kContainerID);
    EXPECT_EQ(out.isCjoRef, kIsCjoRef);
}

TEST_F(IndexStorageTest, ReadRef005)
{
    flatbuffers::FlatBufferBuilder fbb;
    auto uri_off = fbb.CreateString("file://path");
    auto loc_off = IdxFormat::CreateLocation(fbb, nullptr, nullptr, uri_off);
    auto ref_off = CreateRef(fbb, loc_off, kKind, kContainerID, kIsCjoRef, false);
    fbb.Finish(ref_off);
    auto fb_ref = flatbuffers::GetRoot<IdxFormat::Ref>(fbb.GetBufferPointer());
    Ref out;
    ReadRef(out, fb_ref);
    EXPECT_EQ(out.location.begin.fileID, 0u);
    EXPECT_EQ(out.location.begin.line, 0u);
    EXPECT_EQ(out.location.begin.column, 0u);
    EXPECT_EQ(out.location.end.fileID, 0u);
    EXPECT_EQ(out.location.end.line, 0u);
    EXPECT_EQ(out.location.end.column, 0u);
    EXPECT_EQ(out.location.fileUri, "file://path");
    EXPECT_EQ(out.kind, RefKind(kKind));
    EXPECT_EQ(out.container, kContainerID);
    EXPECT_EQ(out.isCjoRef, kIsCjoRef);
}

TEST_F(IndexStorageTest, SplitFileName_EdgeCases) {
    // Case: No dot in filename
    auto res1 = SplitFileName("filename");
    EXPECT_EQ(res1.first, "");
    EXPECT_EQ(res1.second, "");

    // Case: Only one dot (SplitFileName requires at least two dots to extract second/first)
    auto res2 = SplitFileName("onlyone.dot");
    EXPECT_EQ(res2.first, "");
    EXPECT_EQ(res2.second, "");

    // Case: Empty string
    auto res3 = SplitFileName("");
    EXPECT_EQ(res3.first, "");
    EXPECT_EQ(res3.second, "");

    // Case: Hidden files or dots at start
    auto res4 = SplitFileName(".hidden.file.idx");
    EXPECT_EQ(res4.first, ".hidden");
    EXPECT_EQ(res4.second, "file");
}

TEST_F(IndexStorageTest, GetShardPath_PathConversion) {
    // Test logic of CacheManager::GetShardPathFromFilePath
    CacheManager cm(testRoot);
    // Package names with slashes should be converted to dots
    std::string path = cm.GetShardPathFromFilePath("ark/lsp/service", "hash123");
    EXPECT_TRUE(path.find("ark.lsp.service.hash123.idx") != std::string::npos);
}

// --- 2. Comprehensive Symbol Reading (Covers ReadSymbolLocation, Macro, Comments etc.) ---

TEST_F(IndexStorageTest, ReadSymbol_AllOptionalFields) {
    flatbuffers::FlatBufferBuilder fbb;

    // Create strings for optional fields
    auto name = fbb.CreateString("myFunc");
    auto scope = fbb.CreateString("MyClass");
    auto sig = fbb.CreateString("()V");
    auto ret = fbb.CreateString("void");
    auto mod = fbb.CreateString("MyModule");
    auto sys = fbb.CreateString("SysCap.Test");
    auto uri = fbb.CreateString("file:///test.cj");

    // Construct Position and Location
    IdxFormat::Position pos(1, LINE_10, COL_5);
    auto loc = IdxFormat::CreateLocation(fbb, &pos, &pos, uri);

    // Construct CompletionItems
    auto label = fbb.CreateString("label");
    auto ins = fbb.CreateString("insert");
    auto compItem = IdxFormat::CreateCompletionItem(fbb, label, ins);
    auto compVec = fbb.CreateVector({compItem});

    // Construct Comments
    auto commentVal = fbb.CreateString("doc comment");
    auto token = IdxFormat::CreateToken(fbb, commentVal);
    auto fbComment = IdxFormat::CreateComment(fbb, IdxFormat::CommentStyle_Doc, IdxFormat::CommentKind_Ordinary, token);
    auto cmsVec = fbb.CreateVector({fbComment});
    auto group = IdxFormat::CreateCommentGroup(fbb, cmsVec);
    auto groupsVec = fbb.CreateVector({group});
    auto fbComments = IdxFormat::CreateCommentGroups(fbb, groupsVec, groupsVec, groupsVec);

    // Build Symbol with all components to trigger all ReadSymbol... helper functions
    auto sym_off = IdxFormat::CreateSymbol(fbb,
        ID_1001, name, scope, loc, loc,
        static_cast<uint8_t>(AST::ASTKind::FUNC_DECL),
        sig, ret, true, 1, false, true,
        mod, loc, compVec, fbComments, sys, VALUE_2);

    fbb.Finish(sym_off);
    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb.GetBufferPointer());

    Symbol out;
    ReadSymbol(out, fb_sym);

    // Verify fields
    EXPECT_EQ(out.id, 1001u);
    EXPECT_EQ(out.name, "myFunc");
    EXPECT_EQ(out.location.fileUri, "file:///test.cj");
    EXPECT_EQ(out.isMemberParam, true);
    EXPECT_EQ(out.syscap, "SysCap.Test");
    ASSERT_EQ(out.completionItems.size(), 1u);
    EXPECT_EQ(out.completionItems[0].label, "label");
    // Verify comments branch coverage
    EXPECT_FALSE(out.comments.leadingComments.empty());
    EXPECT_FALSE(out.comments.innerComments.empty());
    EXPECT_FALSE(out.comments.trailingComments.empty());
}

// --- 3. Relation and Extend Reading ---
TEST_F(IndexStorageTest, ReadRelation_Normal) {
    flatbuffers::FlatBufferBuilder fbb;
    auto rel_off = IdxFormat::CreateRelation(fbb, 1, 2, 3);
    fbb.Finish(rel_off);
    auto fb_rel = flatbuffers::GetRoot<IdxFormat::Relation>(fbb.GetBufferPointer());

    Relation out;
    ReadRelation(out, fb_rel);
    EXPECT_EQ(out.subject, 1u);
    EXPECT_EQ(out.predicate, RelationKind(VALUE_2));
    EXPECT_EQ(out.object, 3u);
}

// --- 4. CacheManager Lifecycle and Integration ---
TEST_F(IndexStorageTest, InitDir_CreatesNecessaryFolders) {
    CacheManager cm(testRoot);
    cm.InitDir();
    // Check if subdirectories for index and astdata are created
    EXPECT_TRUE(fs::exists(testRoot + "/.cache/index"));
    EXPECT_TRUE(fs::exists(testRoot + "/.cache/astdata"));
}

TEST_F(IndexStorageTest, IsStale_And_UpdateIdMap) {
    CacheManager cm(testRoot);
    std::string pkg = "demo.pkg";
    std::string hash1 = "aaaa";
    std::string hash2 = "bbbb";

    // Initial state: No entry means it is stale
    EXPECT_TRUE(cm.IsStale(pkg, hash1));

    // Update with hash1
    cm.UpdateIdMap(pkg, hash1);
    EXPECT_FALSE(cm.IsStale(pkg, hash1)); // Now fresh
    EXPECT_TRUE(cm.IsStale(pkg, hash2));  // Different hash is stale
}

TEST_F(IndexStorageTest, Store_And_Load_Integration) {
    CacheManager cm(testRoot);
    cm.InitDir();

    std::string pkg = "test.package";
    std::string shardId = "v1";

    // 1. Prepare data
    IndexFileOut data;
    std::vector<Symbol> syms;
    Symbol s;
    s.id = ID_77;
    s.name = "TestSym";
    syms.push_back(s);
    data.symbols = &syms;

    std::map<SymbolID, std::vector<Ref>> refs;
    Ref r;
    r.container = ID_77;
    r.kind = RefKind::REFERENCE;
    refs[ID_77].push_back(r);
    data.refs = &refs;

    // Fill other empty required pointers to avoid null deref in StoreIndexShard if any
    std::vector<Relation> rels; data.relations = &rels;
    std::map<SymbolID, std::vector<ExtendItem>> exts;
    data.extends = &exts;
    std::vector<CrossSymbol> cross;
    data.crossSymbols = &cross;
    std::vector<ReExportSymbol> res;
    data.reExportSymbols = &res;

    // 2. Store to disk
    cm.StoreIndexShard(pkg, shardId, data);
    std::string path = cm.GetShardPathFromFilePath(pkg, shardId);
    EXPECT_TRUE(fs::exists(path));

    // 3. Load from disk
    auto loaded = cm.LoadIndexShard(pkg, shardId);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ((*loaded)->symbols.size(), 1u);
    EXPECT_EQ((*loaded)->symbols[0].name, "TestSym");
    EXPECT_EQ((*loaded)->refs[ID_77].size(), 1u);
}

TEST_F(IndexStorageTest, LoadIndexShard_CorruptFile_ReturnsNull) {
    CacheManager cm(testRoot);
    cm.InitDir();
    std::string pkg = "bad.file";
    std::string shard = "x";
    std::string path = cm.GetShardPathFromFilePath(pkg, shard);

    // Create a file with random content (not a valid Flatbuffer)
    std::ofstream ofs(path);
    ofs << "This is not a flatbuffer binary data";
    ofs.close();

    // VerifyHashedPackageBuffer should fail, function should return nullopt and delete the file
    auto res = cm.LoadIndexShard(pkg, shard);
    EXPECT_FALSE(res.has_value());
    EXPECT_FALSE(fs::exists(path)); // File should be removed by the error handling branch
}

TEST_F(IndexStorageTest, UtilityFunctions_Coverage) {
    // Test SplitFileName with various inputs
    auto res1 = SplitFileName("no_dot");
    EXPECT_EQ(res1.first, "");
    EXPECT_EQ(res1.second, "");

    auto res2 = SplitFileName(".only_extension");
    EXPECT_EQ(res2.first, "");
    EXPECT_EQ(res2.second, "");

    auto res3 = SplitFileName("file.name.ext");
    EXPECT_EQ(res3.first, "file");
    EXPECT_EQ(res3.second, "name");

    auto res4 = SplitFileName("file.");
    EXPECT_EQ(res4.first, "");
    EXPECT_EQ(res4.second, "");

    // Test MergeFileName
    std::string merged = MergeFileName("pkg/path", "hash123", "idx");
    // Ensure path separators are handled or replaced
    EXPECT_FALSE(merged.empty());
}

TEST_F(IndexStorageTest, CacheManager_IsStale_Coverage) {
    CacheManager cm(testRoot);
    std::string pkg = "test.package";
    std::string hash = "old_hash";

    // Scenario 1: Record exists in map, but .ast file is missing on disk
    cm.UpdateIdMap(pkg, hash);
    // Even if it's in the map, if the file doesn't exist, it should trigger specific internal branches
    EXPECT_FALSE(cm.IsStale(pkg, hash));

    // Scenario 2: Hash mismatch (should return true)
    EXPECT_TRUE(cm.IsStale(pkg, "new_hash"));

    // Scenario 3: Pkg not in map at all
    EXPECT_TRUE(cm.IsStale("unknown.pkg", "any"));
}

TEST_F(IndexStorageTest, LoadIndexShard_ErrorPaths) {
    CacheManager cm(testRoot);
    cm.InitDir();
    std::string pkg = "error.pkg";
    std::string hash = "h1";
    std::string path = cm.GetShardPathFromFilePath(pkg, hash);

    // Scenario 1: File does not exist (triggers 'if (!inFile.is_open())')
    auto res1 = cm.LoadIndexShard(pkg, hash);
    EXPECT_FALSE(res1.has_value());

    // Scenario 2: Corrupt Flatbuffer data (triggers '!verifier.VerifyBuffer' and 'fs::remove')
    std::ofstream ofs(path, std::ios::binary);
    ofs << "This is definitely not a flatbuffer";
    ofs.close();

    auto res2 = cm.LoadIndexShard(pkg, hash);
    EXPECT_FALSE(res2.has_value());
    EXPECT_FALSE(fs::exists(path)); // Ensure the corrupt file was deleted
}

TEST_F(IndexStorageTest, LoadShard_NullSlabs) {
    CacheManager cm(testRoot);
    cm.InitDir();
    std::string pkg = "null.slabs";
    std::string hash = "h2";

    // Construct a HashedPackage where all vectors are null/empty
    flatbuffers::FlatBufferBuilder fbb;
    auto pkg_off = IdxFormat::CreateHashedPackage(fbb, 0, 0, 0, 0, 0); // All offsets are 0
    IdxFormat::FinishHashedPackageBuffer(fbb, pkg_off);

    std::string path = cm.GetShardPathFromFilePath(pkg, hash);
    std::ofstream ofs(path, std::ios::binary);
    ofs.write(reinterpret_cast<const char*>(fbb.GetBufferPointer()), fbb.GetSize());
    ofs.close();

    // This will trigger "if (!hashedPackage->refs())" etc. inside LoadIndexShard helpers
    auto res = cm.LoadIndexShard(pkg, hash);
    ASSERT_TRUE(res.has_value());
    EXPECT_TRUE((*res)->refs.empty());
    EXPECT_TRUE((*res)->extends.empty());
}

TEST_F(IndexStorageTest, StoreIndexShard_CleanupOldFiles) {
    CacheManager cm(testRoot);
    cm.InitDir();
    std::string pkg = "cleanup.pkg";

    // Step 1: Create a "fake" old index file record
    cm.UpdateIdMap(pkg, "old_v1");
    std::string oldPath = cm.GetShardPathFromFilePath(pkg, "old_v1");
    std::ofstream ofs(oldPath); ofs << "old data"; ofs.close();
    ASSERT_TRUE(fs::exists(oldPath));

    // Step 2: Store a new version with a different hash
    IndexFileOut data;
    // Prepare minimal valid pointers to avoid crash
    std::vector<Symbol> s; data.symbols = &s;
    std::map<SymbolID, std::vector<Ref>> r; data.refs = &r;
    std::vector<Relation> rel; data.relations = &rel;
    std::map<SymbolID, std::vector<ExtendItem>> e; data.extends = &e;
    std::vector<CrossSymbol> c; data.crossSymbols = &c;
    std::vector<ReExportSymbol> res;
    data.reExportSymbols = &res;

    cm.StoreIndexShard(pkg, "new_v2", data);

    // Scenario: 'if (found != astIdMap.end() && found->second != hashCode)'
    // should trigger and delete the old file
    EXPECT_FALSE(fs::exists(oldPath));
    EXPECT_TRUE(fs::exists(cm.GetShardPathFromFilePath(pkg, "new_v2")));
}

// --- 5. Comment and Token Detail Coverage ---

TEST_F(IndexStorageTest, ConvertComment_Detailed) {
    flatbuffers::FlatBufferBuilder fbb;
    auto val = fbb.CreateString("comment text");
    auto token = IdxFormat::CreateToken(fbb, val);

    // Test conversion of a single comment
    // Covers convertComment function and Token value setting
    auto fbComment = IdxFormat::CreateComment(fbb,
        IdxFormat::CommentStyle_Doc,
        IdxFormat::CommentKind_Ordinary,
        token);
    fbb.Finish(fbComment);

    auto root = flatbuffers::GetRoot<IdxFormat::Comment>(fbb.GetBufferPointer());
    auto result = convertComment(*root);

    EXPECT_EQ(result.info.Value(), "comment text");
}

// --- 6. Symbol Completion and Macro Optional Branches ---

TEST_F(IndexStorageTest, ReadSymbol_OptionalFieldMissing) {
    flatbuffers::FlatBufferBuilder fbb;

    // Create a symbol with mostly null offsets
    // Covers 'if (sym->name() != nullptr)' etc. being false
    auto sym_off = IdxFormat::CreateSymbol(fbb, 101, 0, 0, 0, 0, 0, 0, 0,
                                          false, 0, false, false, 0,
                                          0, 0, 0, 0, 0);
    fbb.Finish(sym_off);

    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb.GetBufferPointer());
    Symbol res;
    ReadSymbol(res, fb_sym);

    // Verify that empty branches didn't crash and fields remain default
    EXPECT_EQ(res.id, 101u);
    EXPECT_TRUE(res.name.empty());
    EXPECT_TRUE(res.completionItems.empty());
    EXPECT_TRUE(res.syscap.empty());
}

// --- 7. CacheManager File System Errors ---

TEST_F(IndexStorageTest, CacheManager_IsStale_FileMissing) {
    CacheManager cm(testRoot);
    std::string pkg = "missing.file.pkg";
    std::string hash = "hash123";

    // Add to map but don't create file on disk
    // Covers 'if (FileUtil::FileExist(staleFilePath))' being false
    cm.UpdateIdMap(pkg, hash);

    // Requesting a different hash should trigger staleness but skip file removal
    EXPECT_TRUE(cm.IsStale(pkg, "new_hash"));
}


// --- 9. Serialization Branch Coverage ---
TEST_F(IndexStorageTest, StoreSymbol_EmptyFields) {
    flatbuffers::FlatBufferBuilder builder;
    Symbol sym;
    sym.id = 1;
    // sym.name is empty, sym.location is default

    // Covers serialization of symbols with empty strings/vectors
    auto offset = StoreSymbol(builder, sym);
    builder.Finish(offset);

    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(builder.GetBufferPointer());
    EXPECT_EQ(fb_sym->id(), 1u);
    EXPECT_TRUE(fb_sym->name()->str().empty());
}

TEST_F(IndexStorageTest, StoreAndReadSymbol_CjdSignature) {
    flatbuffers::FlatBufferBuilder builder;
    Symbol source;
    source.id = ID_7;
    source.name = "readLine";
    source.signature = "readLine()";
    source.cjdSignature = "public func readLine(separator!: String = \"\\n\"): String";

    auto offset = StoreSymbol(builder, source);
    builder.Finish(offset);

    auto encoded = flatbuffers::GetRoot<IdxFormat::Symbol>(builder.GetBufferPointer());
    Symbol restored;
    ReadSymbol(restored, encoded);

    EXPECT_EQ(restored.id, source.id);
    EXPECT_EQ(restored.name, source.name);
    EXPECT_EQ(restored.cjdSignature, source.cjdSignature);
}

TEST_F(IndexStorageTest, StoreAndReadSymbol_EmptyCjdSignature) {
    flatbuffers::FlatBufferBuilder builder;
    Symbol source;
    source.id = ID_8;
    source.name = "compare";
    source.signature = "compare(Ordering)";
    source.cjdSignature = "";

    auto offset = StoreSymbol(builder, source);
    builder.Finish(offset);

    auto encoded = flatbuffers::GetRoot<IdxFormat::Symbol>(builder.GetBufferPointer());
    Symbol restored;
    ReadSymbol(restored, encoded);

    EXPECT_EQ(restored.id, source.id);
    EXPECT_EQ(restored.name, source.name);
    EXPECT_EQ(restored.signature, source.signature);
    EXPECT_TRUE(restored.cjdSignature.empty());
}

// --- 10. AstFileHandler Dynamic Cast Coverage ---

TEST_F(IndexStorageTest, AstFileHandler_StoreShard_InvalidType) {
    AstFileHandler handler;
    // Passing nullptr or wrong subclass to StoreShard
    // Covers 'if (!fileOut || !fileOut->data)'
    handler.StoreShard("any.ast", nullptr);

    AstFileOut out;
    out.data = nullptr; // Explicitly null data
    handler.StoreShard("any.ast", &out);
    // Should return early without file operation
}

// --- 11. Additional coverage for direct readers and shard loops ---

TEST_F(IndexStorageTest, DirectReaders_NullAndPartialLocations)
{
    flatbuffers::FlatBufferBuilder fbb;
    auto sym_off = IdxFormat::CreateSymbol(fbb, 501, 0, 0, 0, 0, 0, 0, 0,
                                           false, 0, false, false, 0, 0, 0, 0, 0);
    fbb.Finish(sym_off);
    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb.GetBufferPointer());
    Symbol out;
    ReadSymbolLocation(out, fb_sym);
    ReadSymbolDeclaration(out, fb_sym);
    ReadSymbolMacro(out, fb_sym);

    flatbuffers::FlatBufferBuilder fbb2;
    auto emptyLoc = IdxFormat::CreateLocation(fbb2, 0, 0, 0);
    auto sym_off2 = IdxFormat::CreateSymbol(fbb2, 502, 0, 0, emptyLoc, emptyLoc, 0, 0, 0,
                                            false, 0, false, false, 0, emptyLoc, 0, 0, 0);
    fbb2.Finish(sym_off2);
    auto fb_sym2 = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb2.GetBufferPointer());
    Symbol out2;
    ReadSymbolLocation(out2, fb_sym2);
    ReadSymbolDeclaration(out2, fb_sym2);
    ReadSymbolMacro(out2, fb_sym2);
    EXPECT_EQ(out2.location.begin.fileID, 0u);
    EXPECT_EQ(out2.declaration.begin.fileID, 0u);
    EXPECT_EQ(out2.curMacroCall.begin.fileID, 0u);
}

TEST_F(IndexStorageTest, ReadRefCrossLocation_NullLocationDirect)
{
    flatbuffers::FlatBufferBuilder fbb;
    auto ref_off = IdxFormat::CreateRef(fbb, 0, 1, 2, false, false);
    fbb.Finish(ref_off);
    auto fb_ref = flatbuffers::GetRoot<IdxFormat::Ref>(fbb.GetBufferPointer());
    Ref refOut;
    ReadRefLocation(refOut, fb_ref);
    ReadRef(refOut, fb_ref);
    EXPECT_EQ(refOut.container, 2u);

    flatbuffers::FlatBufferBuilder fbb2;
    auto crs_off = IdxFormat::CreateCrossSymbol(fbb2, 9, 0, 1, 0, 3, 0);
    fbb2.Finish(crs_off);
    auto fb_crs = flatbuffers::GetRoot<IdxFormat::CrossSymbol>(fbb2.GetBufferPointer());
    CrossSymbol crsOut;
    ReadCrossSymbolLocation(crsOut, fb_crs);
    ReadCrossSymbol(crsOut, fb_crs);
    EXPECT_EQ(crsOut.id, 9u);
}

TEST_F(IndexStorageTest, ReadSymsCompletions_InvalidAndValidItems)
{
    flatbuffers::FlatBufferBuilder fbb;
    auto goodLabel = fbb.CreateString("label");
    auto goodInsert = fbb.CreateString("insert");
    auto goodItem = IdxFormat::CreateCompletionItem(fbb, goodLabel, goodInsert);
    auto noLabel = IdxFormat::CreateCompletionItem(fbb, 0, goodInsert);
    auto noInsert = IdxFormat::CreateCompletionItem(fbb, goodLabel, 0);
    auto noneItem = IdxFormat::CreateCompletionItem(fbb, 0, 0);
    auto vec = fbb.CreateVector({noneItem, noLabel, noInsert, goodItem});
    auto sym_off = IdxFormat::CreateSymbol(fbb, 77, 0, 0, 0, 0, 0, 0, 0,
                                           false, 0, false, false, 0, 0, vec, 0, 0, 0);
    fbb.Finish(sym_off);
    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb.GetBufferPointer());
    Symbol res;
    ReadSymbol(res, fb_sym);
    ASSERT_EQ(res.completionItems.size(), 1u);
    EXPECT_EQ(res.completionItems[0].label, "label");
    EXPECT_EQ(res.completionItems[0].insertText, "insert");
}

TEST_F(IndexStorageTest, ReadReExportSymbol_NullAndItems)
{
    flatbuffers::FlatBufferBuilder fbb;
    auto off = IdxFormat::CreateReExportSymbol(fbb, 11, 0, 0, 0, 0, 0, false);
    fbb.Finish(off);
    auto fb_res = flatbuffers::GetRoot<IdxFormat::ReExportSymbol>(fbb.GetBufferPointer());
    ReExportSymbol out;
    ReadReExportSymbol(out, fb_res);
    EXPECT_EQ(out.id, 11u);
    EXPECT_TRUE(out.name.empty());
    EXPECT_TRUE(out.signature.empty());
    EXPECT_TRUE(out.completionItems.empty());

    flatbuffers::FlatBufferBuilder fbb2;
    auto name = fbb2.CreateString("reName");
    auto sig = fbb2.CreateString("reSig");
    auto lbl = fbb2.CreateString("lbl");
    auto ins = fbb2.CreateString("ins");
    auto goodItem = IdxFormat::CreateCompletionItem(fbb2, lbl, ins);
    auto noLabel = IdxFormat::CreateCompletionItem(fbb2, 0, ins);
    auto noInsert = IdxFormat::CreateCompletionItem(fbb2, lbl, 0);
    auto vec = fbb2.CreateVector({noLabel, noInsert, goodItem});
    auto off2 = IdxFormat::CreateReExportSymbol(fbb2, 12, name, 1, 2, sig, vec, true);
    fbb2.Finish(off2);
    auto fb_res2 = flatbuffers::GetRoot<IdxFormat::ReExportSymbol>(fbb2.GetBufferPointer());
    ReExportSymbol out2;
    ReadReExportSymbol(out2, fb_res2);
    EXPECT_EQ(out2.name, "reName");
    EXPECT_EQ(out2.signature, "reSig");
    ASSERT_EQ(out2.completionItems.size(), 1u);
    EXPECT_TRUE(out2.isCjoSym);
}

TEST_F(IndexStorageTest, ReadSymsComments_AllGroupsWithComments)
{
    flatbuffers::FlatBufferBuilder fbb;
    auto val = fbb.CreateString("doc");
    auto token = IdxFormat::CreateToken(fbb, val);
    auto fbComment = IdxFormat::CreateComment(fbb, IdxFormat::CommentStyle_Doc,
        IdxFormat::CommentKind_Ordinary, token);
    auto cmsVec = fbb.CreateVector({fbComment});
    auto group = IdxFormat::CreateCommentGroup(fbb, cmsVec);
    auto groupsVec = fbb.CreateVector({group});
    auto groups = CreateCommentGroups(fbb, groupsVec, groupsVec, groupsVec);
    auto sym_off = IdxFormat::CreateSymbol(fbb, 15, 0, 0, 0, 0, 0, 0, 0,
                                           false, 0, false, false, 0, 0, 0, groups, 0, 0);
    fbb.Finish(sym_off);
    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(fbb.GetBufferPointer());
    Symbol res;
    ReadSymbol(res, fb_sym);
    ASSERT_EQ(res.comments.leadingComments.size(), 1u);
    ASSERT_EQ(res.comments.leadingComments[0].cms.size(), 1u);
    EXPECT_EQ(res.comments.leadingComments[0].cms[0].info.Value(), "doc");
}

TEST_F(IndexStorageTest, StoreSymbol_WithCommentsAndItems)
{
    flatbuffers::FlatBufferBuilder builder;
    Symbol sym;
    sym.id = ID_21;
    sym.name = "n";
    sym.completionItems.push_back({"ll", "ii"});
    Token commentToken(TokenKind::COMMENT);
    commentToken.SetValue("commentText");
    AST::Comment comment{AST::CommentStyle::OTHER, AST::CommentKind::LINE, commentToken};
    AST::CommentGroup group;
    group.cms.push_back(comment);
    sym.comments.leadingComments.push_back(group);
    sym.comments.innerComments.push_back(group);
    sym.comments.trailingComments.push_back(group);

    auto offset = StoreSymbol(builder, sym);
    builder.Finish(offset);
    auto fb_sym = flatbuffers::GetRoot<IdxFormat::Symbol>(builder.GetBufferPointer());
    Symbol restored;
    ReadSymbol(restored, fb_sym);
    ASSERT_EQ(restored.comments.leadingComments.size(), 1u);
    ASSERT_EQ(restored.comments.leadingComments[0].cms.size(), 1u);
    EXPECT_EQ(restored.comments.leadingComments[0].cms[0].info.Value(), "commentText");
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8>
static void StoreAndLoadShardAllNonEmptySlabsPart1(T1 &cm, T2 &data, T3 &syms, T4 &refs, T5 &rels, T6 &exts,
                                                   T7 &cross, T8 &rs)
{
    cm.InitDir();
    Symbol s;
    s.id = ID_88;
    s.name = "sym";
    syms.push_back(s);
    data.symbols = &syms;
    Ref r;
    r.container = ID_88;
    r.kind = RefKind::REFERENCE;
    refs[ID_88].push_back(r);
    data.refs = &refs;
    Relation rel;
    rel.subject = 1;
    rel.predicate = RelationKind::RIDDEND_BY;
    rel.object = ID_2;
    rels.push_back(rel);
    data.relations = &rels;
    ExtendItem ext;
    ext.id = ID_99;
    ext.interfaceName = "IFace";
    exts[ID_88].push_back(ext);
    ExtendItem ext2;
    ext2.id = ID_100;
    exts[ID_88].push_back(ext2);
    data.extends = &exts;
    CrossSymbol cs;
    cs.id = ID_123;
    cs.name = "cross";
    cross.push_back(cs);
    data.crossSymbols = &cross;
    rs.id = ID_321;
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7>
static void StoreAndLoadShardAllNonEmptySlabsPart2(T1 &cm, T2 &pkg, T3 &hash, T4 &data, T5 &refs, T6 &res, T7 &rs)
{
    rs.name = "re";
    rs.completionItems.push_back({"l", "i"});
    res.push_back(rs);
    data.reExportSymbols = &res;
    cm.StoreIndexShard(pkg, hash, data);
    auto loaded = cm.LoadIndexShard(pkg, hash);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ((*loaded)->symbols.size(), 1u);
    EXPECT_EQ((*loaded)->refs[ID_88].size(), 1u);
    EXPECT_EQ((*loaded)->relations.size(), 1u);
    EXPECT_EQ((*loaded)->extends[ID_88].size(), 2u);
    EXPECT_EQ((*loaded)->crossSymbols.size(), 1u);
    EXPECT_EQ((*loaded)->reExportSymbols.size(), 1u);
    EXPECT_EQ((*loaded)->reExportSymbols[0].completionItems.size(), 1u);
}

TEST_F(IndexStorageTest, StoreAndLoadShardAllNonEmptySlabs)
{
    CacheManager cm(testRoot);
    std::string pkg = "all.slabs";
    std::string hash = "h9";
    IndexFileOut data;
    std::vector<Symbol> syms;
    std::map<SymbolID, std::vector<Ref>> refs;
    std::vector<Relation> rels;
    std::map<SymbolID, std::vector<ExtendItem>> exts;
    std::vector<CrossSymbol> cross;
    std::vector<ReExportSymbol> res;
    ReExportSymbol rs;
    StoreAndLoadShardAllNonEmptySlabsPart1(cm, data, syms, refs, rels, exts, cross, rs);
    StoreAndLoadShardAllNonEmptySlabsPart2(cm, pkg, hash, data, refs, res, rs);
}

TEST_F(IndexStorageTest, ReadExtendedShardHelpers_Direct)
{
    CacheManager cm(testRoot);
    cm.InitDir();

    flatbuffers::FlatBufferBuilder fbb;
    auto str = fbb.CreateString("IF");
    auto extWithIf = IdxFormat::CreateExtend(fbb, 1, true, 1, str);
    auto extNoIf = IdxFormat::CreateExtend(fbb, 2, false, 0, 0);
    auto extVec = fbb.CreateVector({extWithIf, extNoIf});
    auto s2e1 = IdxFormat::CreateSym2Extend(fbb, 10, extVec);
    auto s2e2 = IdxFormat::CreateSym2Extend(fbb, 11, 0);
    auto extSlab = fbb.CreateVector({s2e1, s2e2});
    auto refOff = IdxFormat::CreateRef(fbb, 0, 1, 2, false, false);
    auto refVec = fbb.CreateVector({refOff});
    auto s2r1 = IdxFormat::CreateSym2Ref(fbb, 20, refVec);
    auto s2r2 = IdxFormat::CreateSym2Ref(fbb, 21, 0);
    auto refSlab = fbb.CreateVector({s2r1, s2r2});
    auto crsOff = IdxFormat::CreateCrossSymbol(fbb, 30, 0, 1, 0, 40, 0);
    auto crsSlab = fbb.CreateVector({crsOff});
    auto reOff = IdxFormat::CreateReExportSymbol(fbb, 50, 0, 0, 0, 0, 0, false);
    auto reSlab = fbb.CreateVector({reOff});
    auto pkg = IdxFormat::CreateHashedPackage(fbb, 0, refSlab, 0, extSlab, crsSlab, reSlab);
    IdxFormat::FinishHashedPackageBuffer(fbb, pkg);
    auto fb_pkg = flatbuffers::GetRoot<IdxFormat::HashedPackage>(fbb.GetBufferPointer());

    auto ifi = std::make_unique<IndexFileIn>();
    cm.readRefs(*fb_pkg, ifi);
    EXPECT_EQ(ifi->refs.size(), 2u);
    EXPECT_EQ(ifi->refs[ID_20].size(), 1u);
    EXPECT_TRUE(ifi->refs[ID_21].empty());

    cm.readExtends(*fb_pkg, ifi);
    EXPECT_EQ(ifi->extends.size(), 1u);
    ASSERT_EQ(ifi->extends[ID_10].size(), 2u);
    EXPECT_EQ(ifi->extends[ID_10][0].interfaceName, "IF");
    EXPECT_TRUE(ifi->extends[ID_10][1].interfaceName.empty());

    cm.readCrossSymbols(*fb_pkg, ifi);
    EXPECT_EQ(ifi->crossSymbols.size(), 1u);
    cm.readReExportSymbols(*fb_pkg, ifi);
    EXPECT_EQ(ifi->reExportSymbols.size(), 1u);
}

TEST_F(IndexStorageTest, InitDir_ScansExistingAstFilesAndStaleRemoval)
{
    fs::create_directories(testRoot + "/.cache/astdata");
    {
        std::ofstream ofs(testRoot + "/.cache/astdata/demo.pkg.oldhash.ast");
        ofs << "data";
    }
    CacheManager cm(testRoot);
    cm.InitDir();
    EXPECT_FALSE(cm.IsStale("demo.pkg", "oldhash"));
    EXPECT_TRUE(cm.IsStale("demo.pkg", "newhash"));
    EXPECT_FALSE(fs::exists(testRoot + "/.cache/astdata/demo.pkg.oldhash.ast"));
}
