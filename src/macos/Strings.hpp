#pragma once
#import <Foundation/Foundation.h>
#include "core/core.hpp"

namespace flow {
// Darwin uses 32-bit wchar_t. NSString's unichar buffer is UTF-16.
inline NSString *native(const Str& s) {
    if(s.empty())return @"";
    static_assert(sizeof(wchar_t)==4);
    return [[NSString alloc] initWithBytes:s.data() length:s.size()*sizeof(wchar_t)
                                  encoding:NSUTF32LittleEndianStringEncoding] ?: @"";
}
inline Str fromNSString(NSString *s) {
    if(!s.length)return {};
    NSData *bytes=[s dataUsingEncoding:NSUTF32LittleEndianStringEncoding];
    if(!bytes)throw Error{L"无法转换文本编码。"};
    Str result(bytes.length/sizeof(wchar_t),0);
    [bytes getBytes:result.data() length:bytes.length];
    return result;
}
} // namespace flow
