/** @file
  What the driver needs from a C runtime: two library functions, and the load configuration of the image. The driver
  links no C runtime at all, so it depends on nothing that Windows may lack. Compile with -fno-builtin, or the loops
  would call themselves.

  Windows refuses an image for subsystem version 10.0 whose load configuration names no security cookie: the program
  ends with 0xC000007B before its first instruction. The loader looks for the default value and replaces it.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <stddef.h>
#if defined (_WIN32) && !defined (TANPA_LOAD_CONFIG)
#include <windows.h>

UINT_PTR  __security_cookie = 0x00002B992DDFA232;

const IMAGE_LOAD_CONFIG_DIRECTORY64  _load_config_used = {
  .Size           = sizeof (IMAGE_LOAD_CONFIG_DIRECTORY64),
  .SecurityCookie = (ULONGLONG)&__security_cookie
};
#endif

void *
memcpy (
  void        *To,
  const void  *From,
  size_t      Count
  )
{
  unsigned char        *Out = To;
  const unsigned char  *In  = From;

  while (Count-- != 0) {
    *Out++ = *In++;
  }

  return To;
}

void *
memset (
  void    *To,
  int     Value,
  size_t  Count
  )
{
  unsigned char  *Out = To;

  while (Count-- != 0) {
    *Out++ = (unsigned char)Value;
  }

  return To;
}
