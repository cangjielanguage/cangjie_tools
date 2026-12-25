# Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
# This source file is part of the Cangjie project, licensed under Apache-2.0
# with Runtime Library Exception.
#
# See https://cangjie-lang.cn/pages/LICENSE for license information.

file(GLOB FORMAT_SRC "*.cpp" "NodeFormatter/Decl/*.cpp" "NodeFormatter/Node/*.cpp" "NodeFormatter/Pattern/*.cpp" "NodeFormatter/Expr/*.cpp" "NodeFormatter/Type/*.cpp"  "DocProcessor/*.cpp")
add_library(CangjieFormat OBJECT ${FORMAT_SRC} ${AUTODIFF_SRC})
if(WIN32)
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("#include <windows.h>
        int main() { (void)sizeof(FILE_ID_INFO); (void)FileIdInfo; }" CJFMT_HAS_FILE_ID_INFO)
    if(NOT CJFMT_HAS_FILE_ID_INFO)
        # Request Windows 8 declarations only for the directory implementation.
        set_property(SOURCE Directory.cpp APPEND PROPERTY COMPILE_OPTIONS -U_WIN32_WINNT -D_WIN32_WINNT=0x0602)
    endif()
    target_link_libraries(CangjieFormat PUBLIC ntdll)
endif()
if(CJFMT_CODE_COVERAGE)
    target_compile_options(CangjieFormat PUBLIC "-fno-exceptions")
endif()
