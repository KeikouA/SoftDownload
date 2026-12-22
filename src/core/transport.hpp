#pragma once
#include "core.hpp"

namespace flow {
struct HandshakeFailed {Error error;};
void validateResponse(Kind kind,int code,long long length,const Str& type,bool retryAfter);
// Blocking interface on a worker thread. Each platform streams bytes or a small catalog.
void receive(Job&,Str url,Kind kind,bool direct,bool probe,std::string* metadata=nullptr);
} // namespace flow
