// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

/* Starts XCSoar from a click package. This is not a shell script,
   because the AppArmor profile of Ubuntu Touch does not allow a shell. */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* the only folder for data which the AppArmor profile allows */
#define DATA_DIR ".local/share/xcsoar.jmlich"

int
main(int argc, char **argv)
{
  /* the package folder is the parent of bin/launcher */
  char appdir[PATH_MAX];
  const ssize_t length =
    readlink("/proc/self/exe", appdir, sizeof(appdir) - 1);
  const char *home = getenv("HOME");
  if (length < 0 || home == NULL) {
    fprintf(stderr, "Cannot find the package folder or HOME\n");
    return EXIT_FAILURE;
  }

  appdir[length] = '\0';
  for (int i = 0; i < 2; ++i) {
    char *slash = strrchr(appdir, '/');
    if (slash == NULL) return EXIT_FAILURE;
    *slash = '\0';
  }

  char program[PATH_MAX + 64], libraries[PATH_MAX + 64];
  char data_path[PATH_MAX + 64];
  snprintf(program, sizeof(program), "%s/bin/xcsoar", appdir);
  snprintf(libraries, sizeof(libraries), "%s/lib/" ARCH_TRIPLET, appdir);
  snprintf(data_path, sizeof(data_path), "-datapath=%s/" DATA_DIR, home);

  /* XCSoar looks for translations and fonts in $APPDIR/usr/share */
  setenv("APPDIR", appdir, 1);
  setenv("LD_LIBRARY_PATH", libraries, 1);
  setenv("SDL_VIDEODRIVER", "wayland", 0);

  char **args = calloc(argc + 2, sizeof(*args));
  if (args == NULL) return EXIT_FAILURE;

  args[0] = program;
  args[1] = data_path;
  for (int i = 1; i < argc; ++i)
    args[i + 1] = argv[i];

  execv(program, args);
  perror(program);
  return EXIT_FAILURE;
}
