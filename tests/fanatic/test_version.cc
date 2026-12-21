// SPDX-License-Identifier: GPL-2.0-or-later
#include <cstdio>
#include <cstring>

#include "FN_version.h"

int main()
{
  const char *v = fanatic::version_string();
  if (std::strcmp(v, "0.2.0") != 0) {
    std::printf("FALHOU: versão inesperada '%s'\n", v);
    return 1;
  }
  std::printf("OK: version_string() = %s\n", v);
  return 0;
}
