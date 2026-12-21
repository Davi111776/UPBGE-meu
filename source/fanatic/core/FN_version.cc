/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FN_version.h"

#define FN_STR_(x) #x
#define FN_STR(x) FN_STR_(x)

namespace fanatic {

const char *version_string()
{
  return FN_STR(FANATIC_VERSION_MAJOR) "." FN_STR(FANATIC_VERSION_MINOR) "." FN_STR(
      FANATIC_VERSION_PATCH);
}

}  // namespace fanatic
