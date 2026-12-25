/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_library_h__
#define core_library_h__

#include <string>

namespace Nidium {
namespace Core {

/* The shared libraries that are loaded while the application runs */
namespace Library {

/* NULL and |error| if it can't. |path| NULL : what the process has already */
void *Open(const char *path, std::string *error = nullptr);
void *Symbol(void *library, const char *name);
void Close(void *library);

} // namespace Library

} // namespace Core
} // namespace Nidium

#endif
